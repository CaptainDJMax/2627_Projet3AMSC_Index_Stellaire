"""Mise à l'heure du Raspberry Pi par le téléphone (4 décembre 2026).

Le Pi n'a pas d'horloge qui tient quand il est éteint : sans Internet, il repart avec la
dernière heure connue, et le ciel calculé est faux. Quand le téléphone partage sa position
(avec le code de pilotage), il envoie aussi son heure ; si l'écart dépasse ECART_MINI_S, le
serveur demande au système de se régler, par un petit script lancé avec sudo (le service ne
tourne pas en root). Rien n'est fait si config_locale.json n'a pas "regler_horloge": true
(PC de développement) ni si le Pi est déjà synchronisé par Internet.

Le script et la règle sudo s'installent une fois : deploiement/installer_heure.sh.
"""

import logging
import subprocess

from django.conf import settings
from django.utils import timezone

logger = logging.getLogger(__name__)

ECART_MINI_S = 30  # en dessous, inutile de toucher à l'horloge (le réseau ajoute déjà un peu de retard)
CODE_DEJA_A_L_HEURE = 3  # code de sortie du script quand l'heure vient d'Internet


def regler(heure_client):
    """Règle l'horloge sur `heure_client` (datetime avec fuseau) si besoin.
    Renvoie {"ecart_s", "reglee", "message"} pour la réponse au navigateur."""
    ecart = (heure_client - timezone.now()).total_seconds()
    resultat = {"ecart_s": round(ecart, 1), "reglee": False}
    if abs(ecart) < ECART_MINI_S:
        return {**resultat, "message": "Le Pi est déjà à l'heure."}
    if not settings.REGLER_HORLOGE:
        return {**resultat, "message": "Mise à l'heure désactivée sur ce serveur."}
    try:
        fin = subprocess.run(
            ["sudo", "-n", settings.SCRIPT_HEURE, str(int(heure_client.timestamp()))],
            capture_output=True, text=True, timeout=10,
        )
    except (OSError, subprocess.TimeoutExpired) as erreur:
        logger.warning("Mise à l'heure impossible : %s", erreur)
        return {**resultat, "message": "Mise à l'heure impossible (voir deploiement/installer_heure.sh)."}
    if fin.returncode == 0:
        return {**resultat, "reglee": True, "message": f"Heure du Pi corrigée de {round(ecart)} s."}
    if fin.returncode == CODE_DEJA_A_L_HEURE:
        return {**resultat, "message": "Le Pi est à l'heure d'Internet : rien n'a été changé."}
    logger.warning("Mise à l'heure refusée (code %s) : %s", fin.returncode, fin.stderr.strip())
    return {**resultat, "message": "Mise à l'heure impossible (voir deploiement/installer_heure.sh)."}
