import json
import logging
import math
from datetime import datetime, timedelta

from django.http import JsonResponse
from django.urls import reverse
from django.utils import timezone
from django.views.decorators.csrf import csrf_exempt
from django.views.decorators.http import require_GET, require_POST

from ciel.astro import instant_depuis, maintenant
from ciel.lieu import lieu_partage
from ciel.models import ObjetCeleste

from . import pilotage, securite, services
from .models import Appareil

logger = logging.getLogger(__name__)

INTERVALLE_MS = 1000  # cadence de synchronisation demandée à l'appareil


def _erreur(message, statut):
    return JsonResponse({"erreur": message}, status=statut)


def _refus_soleil(erreur):
    """Partie 14 : cible trop près du Soleil. 422 avec le champ ajouté `soleil` (écart en degrés)."""
    return JsonResponse(
        {"erreur": str(erreur), "soleil": {"separation_deg": round(erreur.separation, 1),
                                           "minimum_deg": securite.ANGLE_MINI_SOLEIL}},
        status=422,
    )


# ===========================================================================
# Côté appareil (ESP32) : authentifié par un jeton, pas de session ni de CSRF
# ===========================================================================


def _appareil_authentifie(request):
    entete = request.headers.get("Authorization", "")
    if not entete.startswith("Bearer "):
        return None
    return Appareil.objects.filter(jeton=entete[7:].strip()).first()


def _nombre(corps, cle, mini, maxi):
    """Nombre optionnel du corps JSON, borné. ValueError s'il est invalide."""
    valeur = corps.get(cle)
    if valeur is None:
        return None
    if isinstance(valeur, bool) or not isinstance(valeur, (int, float)):
        raise ValueError(cle)
    if not math.isfinite(valeur) or not mini <= valeur <= maxi:
        raise ValueError(cle)
    return float(valeur)


def _commande_pour_appareil(appareil, instant):
    commande = services.commande_active(appareil)
    if commande is None:
        return None
    try:
        cible = services.cible_de(commande, instant)
    except (KeyError, ValueError):
        logger.warning("Cible impossible à calculer pour %s", commande.nom)
        return None
    quand = instant.utc_datetime()
    lieu = services.lieu_observation(appareil)
    return {
        "id": commande.id,
        "mode": "pointer",
        "objet": commande.resume_objet(quand),  # id None pour un point du ciel (8.4)
        "coordonnees": commande.coordonnees_a(quand),  # 8.4 : {ra, dec} pour un point du ciel, sinon None
        "etape": services.etape_resumee(commande, quand),  # 8.5 : {numero, total, fin} pendant une visite
        "cible": cible,
        # Partie 6.1 : où télécharger la trajectoire longue (une fois par nouvelle commande)
        "trajectoire": reverse("appareil:trajectoire"),
        # 4 décembre 2026 : lieu pour lequel la cible est calculée (GPS de l'appareil, sinon
        # téléphone partagé, sinon lieu par défaut). S'il diffère du `lieu` de la trajectoire
        # téléchargée, l'appareil la retélécharge (le téléphone a donné une nouvelle position).
        "lieu": {k: lieu[k] for k in ("latitude", "longitude", "altitude_m")},
    }


@csrf_exempt
@require_POST
def synchroniser(request):
    """L'appareil envoie son état et reçoit sa consigne, en un seul aller-retour."""
    appareil = _appareil_authentifie(request)
    if appareil is None:
        return _erreur("Jeton d'appareil manquant ou invalide.", 401)

    try:
        corps = json.loads(request.body or b"{}")
        if not isinstance(corps, dict):
            raise ValueError("corps")
        azimut = _nombre(corps, "azimut", -3600, 3600)  # la bague collectrice tourne sans fin
        elevation = _nombre(corps, "elevation", -90, 90)
        batterie = _nombre(corps, "batterie", 0, 100)
        mode = corps.get("mode", appareil.mode)
        if mode not in Appareil.Mode.values:
            raise ValueError("mode")
        # Partie 6.2 : position GPS, facultative ; latitude et longitude vont ensemble
        latitude = _nombre(corps, "latitude", -90, 90)
        longitude = _nombre(corps, "longitude", -180, 180)
        altitude_m = _nombre(corps, "altitude_m", -500, 9000)
        if (latitude is None) != (longitude is None):
            raise ValueError("latitude/longitude")
    except ValueError:
        return _erreur(
            "Corps JSON invalide (azimut, elevation, batterie, mode, latitude, longitude, altitude_m).", 400
        )

    appareil.derniere_vue = timezone.now()
    appareil.mode = mode
    if azimut is not None:
        appareil.azimut = azimut % 360
    if elevation is not None:
        appareil.elevation = elevation
    if batterie is not None:
        appareil.batterie = round(batterie)
    if latitude is not None:
        appareil.latitude, appareil.longitude = latitude, longitude
        appareil.altitude_m = altitude_m if altitude_m is not None else appareil.altitude_m
        appareil.lieu_mis_a_jour = appareil.derniere_vue
    appareil.save()

    instant = maintenant()
    lieu = services.lieu_observation(appareil)
    return JsonResponse({
        "heure_serveur": instant.utc_iso(),
        "intervalle_ms": INTERVALLE_MS,
        "commande": _commande_pour_appareil(appareil, instant),
        # 18 décembre 2026 : où le serveur place l'appareil, même sans commande (le STM32 le
        # connaît toujours : SGP4 de l'ISS, affichage, journal). source : "gps" (le sien),
        # "telephone" (partagé avec le code) ou "defaut" (LIEU_PAR_DEFAUT des réglages).
        "lieu": {
            **{k: lieu[k] for k in ("latitude", "longitude", "altitude_m")},
            "source": services.source_du_lieu(appareil),
        },
    })


@require_GET
def trajectoire_appareil(request):
    """Partie 6.1 : la trajectoire longue de la commande en cours, pour l'autonomie.

    L'appareil la télécharge quand l'id de la commande change, puis suit seul en interpolant
    entre deux points : il continue même si le réseau tombe. ?heures=1..48 (défaut 48).
    Réponse : {commande, type: "positions", debut, pas_s, format, points[[azimut, elevation]],
    tle, lieu}, ou {commande: null} sans commande.

    Partie 6.2 : pour un satellite, `tle` = {nom, ligne1, ligne2, epoque} (sinon null) : le robot
    calcule la position avec SGP4 ; les points (toutes les 5 s sur 6 h) servent de secours et de
    contrôle. `lieu` = le lieu pour lequel les points sont calculés (GPS de l'appareil s'il l'a
    envoyé)."""
    appareil = _appareil_authentifie(request)
    if appareil is None:
        return _erreur("Jeton d'appareil manquant ou invalide.", 401)
    commande = services.commande_active(appareil)
    if commande is None:
        return JsonResponse({"commande": None})
    try:
        heures = int(request.GET.get("heures", services.DUREE_TRAJECTOIRE_H))
    except ValueError:
        return _erreur("Paramètre 'heures' invalide (entier de 1 à 48).", 400)
    heures = max(1, min(services.DUREE_TRAJECTOIRE_H, heures))

    # Début à la seconde entière : `debut` est envoyé sans fraction de seconde, et l'ISS
    # parcourt jusqu'à 1° par seconde (sans cet arrondi, 0,4° d'erreur sur chaque point).
    debut = instant_depuis(maintenant().utc_datetime().replace(microsecond=0))
    try:
        traj = services.trajectoire_pour_appareil(commande, debut, heures)
    except (KeyError, ValueError) as erreur:
        logger.warning("Trajectoire impossible à calculer pour %s : %s", commande.nom, erreur)
        return _erreur(f"Trajectoire impossible à calculer pour cet objet ({erreur}).", 422)
    return JsonResponse({
        "commande": {"id": commande.id, "objet": commande.resume_objet()},
        "type": "positions",  # toujours des points ; un satellite a en plus son TLE (champ tle)
        "debut": debut.utc_iso(),
        "pas_s": traj["pas_s"],
        "format": ["azimut", "elevation"],
        "points": traj["points"],
        "tle": traj["tle"],  # Partie 6.2
        "lieu": traj["lieu"],  # Partie 6.2
    })


# ===========================================================================
# Côté interface web : état, choix d'une cible, arrêt
# ===========================================================================


def _etat(appareil, secours=None):
    """Ce que l'interface affiche : l'appareil, la commande en cours, l'écart.
    `secours` (Partie 6.4) : position partagée par ce navigateur, utilisée tant que le robot
    n'a pas encore de GPS à lui — jamais à la place d'un GPS déjà rapporté."""
    if appareil is None:
        return {"appareil": None, "commande": None, "ecart_deg": None}

    commande = services.commande_active(appareil)
    resume_commande = None
    ecart = None
    if commande is not None:
        try:
            cible = services.cible_de(commande, secours=secours)
        except (KeyError, ValueError):
            cible = None
        resume_commande = {
            "objet": commande.resume_objet(),
            "coordonnees": commande.coordonnees,  # 8.4
            "programme": services.programme_resume(commande),  # 8.5 : la visite guidée, ou None
            "depuis": commande.cree_le.isoformat(),
            "cible": cible,
        }
        if cible and appareil.azimut is not None and appareil.elevation is not None:
            ecart = round(
                services.ecart_angulaire(
                    (appareil.azimut, appareil.elevation), (cible["azimut"], cible["elevation"])
                ),
                2,
            )

    ciel = services.position_ciel_du_bras(appareil, secours=secours)
    return {
        "appareil": {
            "nom": appareil.nom,
            "connecte": appareil.connecte,
            "derniere_vue": appareil.derniere_vue.isoformat() if appareil.derniere_vue else None,
            "azimut": appareil.azimut,
            "elevation": appareil.elevation,
            "batterie": appareil.batterie,
            "mode": appareil.mode,
            "ra": ciel["ra"] if ciel else None,
            "dec": ciel["dec"] if ciel else None,
        },
        "commande": resume_commande,
        "ecart_deg": ecart,
    }


def _reponse_etat(request, appareil):
    """L'état du pointage, plus le champ « pilotage » (ce navigateur peut-il piloter le bras ?)."""
    return JsonResponse({**_etat(appareil, secours=lieu_partage(request)), "pilotage": pilotage.etat(request)})


@require_GET
def etat_pointage(request):
    return _reponse_etat(request, services.appareil_principal())


@require_POST
@pilotage.pilotage_requis
def definir_commande(request):
    appareil = services.appareil_principal()
    if appareil is None:
        return _erreur("Aucun appareil enregistré.", 404)
    try:
        corps = json.loads(request.body or b"{}")
        if not isinstance(corps, dict):
            raise ValueError("corps")
        if "objet_id" not in corps and "ra" in corps:
            # Partie 8.4 (F18) : un point du ciel {"ra": 0..360, "dec": -90..90, "nom": facultatif}
            ra = _nombre(corps, "ra", -360, 360)
            dec = _nombre(corps, "dec", -90, 90)
            nom = corps.get("nom", "")
            if ra is None or dec is None or not isinstance(nom, str) or len(nom) > 60:
                raise ValueError("point")
            try:  # Partie 14 : jamais vers le Soleil
                securite.verifier(f"radec:{ra % 360},{dec}", nom.strip() or "Point du ciel",
                                  services.lieu_observation(appareil, lieu_partage(request)), timezone.now(),
                                  services.DUREE_TRAJECTOIRE_H * 3600)
            except securite.TropPresDuSoleil as erreur:
                return _refus_soleil(erreur)
            services.definir_point(appareil, ra, dec, nom.strip())
            return _reponse_etat(request, appareil)
        objet_id = corps["objet_id"]
        if isinstance(objet_id, bool) or not isinstance(objet_id, int):
            raise ValueError("objet_id")
    except (ValueError, KeyError, TypeError):
        return _erreur(
            'Corps JSON attendu : {"objet_id": <entier>} ou {"ra": <degrés>, "dec": <degrés>}.', 400
        )

    objet = ObjetCeleste.objects.filter(pk=objet_id).exclude(identifiant_skyfield="").first()
    if objet is None:
        return _erreur("Objet introuvable ou sans identifiant Skyfield.", 404)

    heures = services.DUREE_SATELLITE_H if services.est_satellite(objet) else services.DUREE_TRAJECTOIRE_H
    try:  # Partie 14 : jamais vers le Soleil
        securite.verifier(objet.identifiant_skyfield, objet.nom,
                          services.lieu_observation(appareil, lieu_partage(request)), timezone.now(), heures * 3600)
    except securite.TropPresDuSoleil as erreur:
        return _refus_soleil(erreur)
    except (KeyError, ValueError):
        pass  # position non calculable (TLE absent...) : la trajectoire le signalera (422), comme avant
    services.definir_cible(appareil, objet)
    return _reponse_etat(request, appareil)


@require_POST
@pilotage.pilotage_requis
def definir_visite(request):
    """Partie 8.5 (F22) : lancer une visite guidée.
    {"debut": ISO 8601 ou null (maintenant), "etapes": [{"objet_id": n, "duree_min": 1..240} ou
    {"ra": .., "dec": .., "nom": facultatif, "duree_min": ..}]} ; 20 étapes au plus, 48 h au plus,
    début entre maintenant et 48 h. Pas de satellite (il ne passe que quelques minutes)."""
    appareil = services.appareil_principal()
    if appareil is None:
        return _erreur("Aucun appareil enregistré.", 404)
    try:
        corps = json.loads(request.body or b"{}")
        if not isinstance(corps, dict):
            raise ValueError("corps")
        brutes = corps["etapes"]
        if not isinstance(brutes, list) or not 1 <= len(brutes) <= services.ETAPES_MAX:
            raise ValueError("etapes")
        etapes = []
        for b in brutes:
            if not isinstance(b, dict):
                raise ValueError("etape")
            duree = b.get("duree_min")
            if isinstance(duree, bool) or not isinstance(duree, int) or not 1 <= duree <= services.DUREE_ETAPE_MAX_MIN:
                raise ValueError("duree_min")
            if "objet_id" in b:
                if isinstance(b["objet_id"], bool) or not isinstance(b["objet_id"], int):
                    raise ValueError("objet_id")
                objet = ObjetCeleste.objects.filter(pk=b["objet_id"]).exclude(identifiant_skyfield="").first()
                if objet is None:
                    return _erreur(f"Objet {b['objet_id']} introuvable ou sans identifiant de calcul.", 404)
                if objet.identifiant_skyfield.startswith("sat:"):
                    return _erreur(f"{objet.nom} : un satellite ne peut pas faire partie d'une visite.", 400)
                etapes.append({"objet": objet, "duree_s": duree * 60})
            else:
                ra, dec = _nombre(b, "ra", -360, 360), _nombre(b, "dec", -90, 90)
                nom = b.get("nom", "")
                if ra is None or dec is None or not isinstance(nom, str) or len(nom) > 60:
                    raise ValueError("point")
                etapes.append({"ra": ra, "dec": dec, "nom": nom.strip(), "duree_s": duree * 60})
        maintenant_dt = timezone.now()
        texte = corps.get("debut")
        if texte is None:
            debut = maintenant_dt
        else:
            debut = datetime.fromisoformat(str(texte).replace("Z", "+00:00"))
            if debut.tzinfo is None:
                raise ValueError("debut sans fuseau")
            if not maintenant_dt - timedelta(minutes=5) <= debut <= maintenant_dt + timedelta(hours=48):
                return _erreur("Le début doit être entre maintenant et dans 48 h.", 400)
    except (ValueError, KeyError, TypeError):
        return _erreur(
            'Corps JSON attendu : {"debut": ISO ou null, "etapes": [{"objet_id": n, "duree_min": 1..240}, ...]}.', 400
        )
    try:  # Partie 14 : aucune étape vers le Soleil (chacune sur sa fenêtre de temps)
        securite.verifier_visite(
            [{"identifiant": e["objet"].identifiant_skyfield if e.get("objet") else f"radec:{e['ra'] % 360},{e['dec']}",
              "nom": e["objet"].nom if e.get("objet") else (e["nom"] or "Point du ciel"),
              "duree_s": e["duree_s"]} for e in etapes],
            services.lieu_observation(appareil, lieu_partage(request)), debut,
        )
    except securite.TropPresDuSoleil as erreur:
        return _refus_soleil(erreur)
    except (KeyError, ValueError):
        return _erreur("Une étape n'est pas calculable.", 422)
    services.definir_visite(appareil, etapes, debut)
    return _reponse_etat(request, appareil)


@require_POST
@pilotage.pilotage_requis
def arreter_pointage(request):
    appareil = services.appareil_principal()
    if appareil is None:
        return _erreur("Aucun appareil enregistré.", 404)
    services.arreter(appareil)
    return _reponse_etat(request, appareil)


# ===========================================================================
# Partie 5 : le code de pilotage (ouvrir / fermer l'autorisation de ce navigateur)
# ===========================================================================


@require_POST
def ouvrir_pilotage(request):
    """POST {"code": "..."} : un bon code autorise ce navigateur pendant 30 jours."""
    if not pilotage.code_configure():
        return _erreur("Code de pilotage non configuré sur le serveur (fichier code_pilotage.txt).", 503)
    attente = pilotage.secondes_de_blocage(request)
    if attente:
        return JsonResponse(
            {"erreur": "Trop d'essais. Réessaie plus tard.", "attente_s": attente}, status=429
        )
    try:
        code = json.loads(request.body or b"{}")["code"]
        if not isinstance(code, str):
            raise ValueError("code")
    except (ValueError, KeyError, TypeError):
        return _erreur('Corps JSON attendu : {"code": "..."}.', 400)

    if pilotage.code_correct(code):
        pilotage.oublier_echecs(request)
        pilotage.autoriser(request)
        return JsonResponse({"pilotage": pilotage.etat(request)})

    restants = pilotage.noter_echec(request)
    if restants == 0:
        logger.warning("Pilotage : trop de codes faux depuis %s", request.META.get("REMOTE_ADDR"))
        return JsonResponse(
            {"erreur": "Trop d'essais. Réessaie plus tard.", "attente_s": pilotage.secondes_de_blocage(request)},
            status=429,
        )
    return JsonResponse({"erreur": "Code incorrect.", "essais_restants": restants}, status=403)


@require_POST
def fermer_pilotage(request):
    """Retire l'autorisation de ce navigateur (bouton « Verrouiller »)."""
    pilotage.retirer(request)
    return JsonResponse({"pilotage": pilotage.etat(request)})
