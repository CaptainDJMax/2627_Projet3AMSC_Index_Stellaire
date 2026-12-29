"""4 décembre 2026 : le téléphone donne sa position au bras (tant qu'il n'a pas de GPS) et
remet le Pi à l'heure ; la page en HTTPS derrière Caddy est acceptée par Django."""

import json
import os
import subprocess
import tempfile
from datetime import timedelta
from pathlib import Path
from unittest.mock import patch

from django.conf import settings
from django.test import Client, SimpleTestCase, TestCase, override_settings
from django.utils import timezone

from ciel.models import ObjetCeleste
from index_stellaire import config_locale as cl

from . import horloge, services
from .models import Appareil

CODE = "code-de-test"
CAPE_TOWN = {"latitude": -33.9, "longitude": 18.4, "altitude_m": 10.0}
LYON = {"latitude": 45.764, "longitude": 4.8357, "altitude_m": 170.0}


def ms(quand):
    return int(quand.timestamp() * 1000)


@override_settings(CODE_PILOTAGE=CODE)
class PositionDuTelephoneTests(TestCase):
    def setUp(self):
        self.appareil = Appareil.objects.create()
        self.jupiter = ObjetCeleste.objects.create(
            nom="Jupiter", categorie="planete", identifiant_skyfield="jupiter barycenter"
        )
        self.entete = {"HTTP_AUTHORIZATION": f"Bearer {self.appareil.jeton}"}

    def autoriser(self):
        r = self.client.post("/api/pointage/pilotage/", {"code": CODE}, content_type="application/json")
        self.assertEqual(r.status_code, 200)

    def partager(self, corps):
        return self.client.post("/api/ciel/lieu/", corps, content_type="application/json")

    def sync(self):
        return self.client.post("/api/appareil/sync/", {}, content_type="application/json", **self.entete).json()

    def test_sans_code_la_carte_seule_utilise_la_position(self):
        d = self.partager(CAPE_TOWN).json()
        self.assertEqual(d["lieu"], CAPE_TOWN)
        self.assertEqual(d["bras"], "code_requis")
        self.assertIsNone(d["heure"])
        self.appareil.refresh_from_db()
        self.assertIsNone(services.lieu_telephone(self.appareil))
        self.assertEqual(services.lieu_observation(self.appareil), settings.LIEU_PAR_DEFAUT)

    def test_avec_code_le_bras_calcule_depuis_le_telephone(self):
        self.autoriser()
        d = self.partager(CAPE_TOWN).json()
        self.assertEqual(d["bras"], "envoye")
        self.appareil.refresh_from_db()
        self.assertEqual(services.lieu_observation(self.appareil), CAPE_TOWN)
        self.assertIsNotNone(self.appareil.telephone_mis_a_jour)
        # La synchronisation donne le lieu, la trajectoire aussi : l'appareil peut comparer
        services.definir_cible(self.appareil, self.jupiter)
        commande = self.sync()["commande"]
        self.assertEqual(commande["lieu"], CAPE_TOWN)
        traj = self.client.get("/api/appareil/trajectoire/?heures=1", **self.entete).json()
        self.assertEqual(traj["lieu"], commande["lieu"])
        # Un autre navigateur, sans position à lui, voit aussi la carte depuis le téléphone
        self.assertEqual(Client().get("/api/ciel/objets/").json()["lieu"], CAPE_TOWN)

    def test_lieu_toujours_dans_la_synchronisation(self):
        """18 décembre 2026 : l'appareil connaît son lieu et sa source, même sans commande."""
        self.assertEqual(self.sync()["lieu"]["source"], "defaut")
        self.autoriser()
        self.partager(CAPE_TOWN)
        d = self.sync()
        self.assertIsNone(d["commande"])
        self.assertEqual(d["lieu"], {**CAPE_TOWN, "source": "telephone"})
        d = self.client.post("/api/appareil/sync/", LYON, content_type="application/json", **self.entete).json()
        self.assertEqual(d["lieu"], {**LYON, "source": "gps"})

    def test_le_gps_du_robot_reste_prioritaire(self):
        self.autoriser()
        self.partager(CAPE_TOWN)
        self.client.post("/api/appareil/sync/", LYON, content_type="application/json", **self.entete)
        self.appareil.refresh_from_db()
        self.assertEqual(services.lieu_observation(self.appareil), LYON)

    def test_retirer_avec_code_efface_la_position_du_bras(self):
        self.autoriser()
        self.partager(CAPE_TOWN)
        d = self.partager({"partager": False}).json()
        self.assertEqual(d["bras"], "retire")
        self.appareil.refresh_from_db()
        self.assertIsNone(services.lieu_telephone(self.appareil))

    def test_sans_appareil(self):
        Appareil.objects.all().delete()
        self.assertEqual(self.partager(CAPE_TOWN).json()["bras"], "aucun_appareil")

    def test_heure_envoyee_a_la_mise_a_l_heure(self):
        self.autoriser()
        heure = timezone.now() + timedelta(minutes=5)
        with patch("appareil.horloge.regler", return_value={"ecart_s": 300.0, "reglee": True, "message": "ok"}) as regler:
            d = self.partager({**CAPE_TOWN, "heure_client": ms(heure)}).json()
        self.assertEqual(d["heure"]["reglee"], True)
        envoyee = regler.call_args.args[0]
        self.assertLess(abs((envoyee - heure).total_seconds()), 0.01)

    def test_heure_sans_code_ignoree(self):
        with patch("appareil.horloge.regler") as regler:
            d = self.partager({**CAPE_TOWN, "heure_client": ms(timezone.now())}).json()
        regler.assert_not_called()
        self.assertIsNone(d["heure"])

    def test_heure_invalide_refusee(self):
        for heure in ["demain", True, 12, 9e15]:
            with self.subTest(heure=heure):
                self.assertEqual(self.partager({**CAPE_TOWN, "heure_client": heure}).status_code, 400)


class HorlogeTests(SimpleTestCase):
    def test_deja_a_l_heure(self):
        with patch("appareil.horloge.subprocess.run") as run:
            r = horloge.regler(timezone.now() + timedelta(seconds=5))
        run.assert_not_called()
        self.assertFalse(r["reglee"])

    @override_settings(REGLER_HORLOGE=False)
    def test_desactivee_par_defaut(self):
        with patch("appareil.horloge.subprocess.run") as run:
            r = horloge.regler(timezone.now() + timedelta(hours=2))
        run.assert_not_called()
        self.assertFalse(r["reglee"])
        self.assertAlmostEqual(r["ecart_s"], 7200, delta=2)

    @override_settings(REGLER_HORLOGE=True, SCRIPT_HEURE="/chemin/du/script")
    def test_lance_le_script_avec_sudo(self):
        heure = timezone.now() + timedelta(hours=2)
        fini = subprocess.CompletedProcess([], 0, "", "")
        with patch("appareil.horloge.subprocess.run", return_value=fini) as run:
            r = horloge.regler(heure)
        self.assertTrue(r["reglee"])
        self.assertEqual(run.call_args.args[0], ["sudo", "-n", "/chemin/du/script", str(int(heure.timestamp()))])

    @override_settings(REGLER_HORLOGE=True)
    def test_heure_internet_ou_echec(self):
        heure = timezone.now() + timedelta(hours=2)
        for code, reglee in [(3, False), (1, False)]:
            with patch("appareil.horloge.subprocess.run", return_value=subprocess.CompletedProcess([], code, "", "x")):
                self.assertEqual(horloge.regler(heure)["reglee"], reglee)
        with patch("appareil.horloge.subprocess.run", side_effect=FileNotFoundError("sudo")):
            self.assertFalse(horloge.regler(heure)["reglee"])


class HttpsDerriereCaddyTests(TestCase):
    """Le bug du 4 décembre : derrière Caddy, Django refusait les envois de la page en https."""

    def envoyer(self):
        client = Client(enforce_csrf_checks=True)
        client.get("/", HTTP_HOST="index.stellaire")
        jeton = client.cookies["csrftoken"].value
        return client.post(
            "/api/ciel/lieu/", json.dumps(CAPE_TOWN), content_type="application/json",
            HTTP_HOST="index.stellaire", HTTP_ORIGIN="https://index.stellaire",
            HTTP_X_FORWARDED_PROTO="https", HTTP_X_CSRFTOKEN=jeton,
        )

    def test_refuse_sans_le_reglage(self):
        self.assertEqual(self.envoyer().status_code, 403)

    @override_settings(
        SECURE_PROXY_SSL_HEADER=("HTTP_X_FORWARDED_PROTO", "https"),
        CSRF_TRUSTED_ORIGINS=["https://index.stellaire"],
    )
    def test_accepte_avec_le_reglage(self):
        self.assertEqual(self.envoyer().status_code, 200)


class ConfigHttpsTests(SimpleTestCase):
    def setUp(self):
        self.dossier = Path(tempfile.mkdtemp())
        environ = {k: v for k, v in os.environ.items() if not k.startswith("INDEX_STELLAIRE_")}
        patcher = patch.dict(os.environ, environ, clear=True)
        patcher.start()
        self.addCleanup(patcher.stop)

    def ecrire(self, contenu):
        (self.dossier / "config_locale.json").write_text(contenu, encoding="utf-8")

    def test_cles_https_et_horloge(self):
        self.ecrire('{"production": true, "hotes": ["index.stellaire", "192.168.4.1"], '
                    '"https": true, "regler_horloge": true}')
        config = cl.lire_config(self.dossier)
        self.assertTrue(config["https"])
        self.assertEqual(cl.origines_https(config), ["https://index.stellaire", "https://192.168.4.1"])

    def test_valeur_non_booleenne_refusee(self):
        for cle in ("https", "regler_horloge"):
            with self.subTest(cle=cle):
                self.ecrire(f'{{"{cle}": "oui"}}')
                with self.assertRaises(cl.ConfigInvalide):
                    cl.lire_config(self.dossier)
