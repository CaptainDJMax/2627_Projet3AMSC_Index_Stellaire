# Index Stellaire : fiche à faire

## Le projet 

**Ce qu'on peut faire aujourd'hui**, en résumé :
- Regarder le ciel en temps réel ou accéléré (×1 à ×600), tourner et zoomer, chercher un astre.
- Voir le Soleil, la Lune (avec sa vraie phase) et quelques objets de ciel profond dessinés à
  leur taille réelle dans le ciel, pas comme un simple point.
- Ouvrir la fiche d'un astre : description, image créditée, magnitude, distance, lever/coucher,
  meilleur moment pour l'observer ce soir.
- Demander au bras de pointer un astre, un point quelconque du ciel (appui long sur la carte),
  ou une **visite guidée** de plusieurs étapes avec horaires calculés à l'avance.
- Voir les événements à venir : phases de Lune, rapprochements planète-planète, pluies d'étoiles
  filantes, éclipses, passages de l'ISS, aurores possibles, comètes brillantes.
- Partager la position du téléphone quand le bras n'est pas connecté (bouton 📍), pour que les
  calculs restent corrects même sans GPS sur le robot. (Utilisation de l'application sans le robot)
- Tenir un historique des pointages du bras. (à voir)
- Piloter le bras est protégé par un code (je sais pas si cela sert vraiment)
- Le serveur **refuse d'office** toute commande qui approcherait le Soleil à moins de 10°. (en vrai peut etre pouvoir pointer le soleil si on est en intérieur)

## Où en est le projet

| Parties | Contenu | État |
|---|---|---|
| 0 à 2 | Projet, base des astres, calculs Skyfield et API du ciel | fait |
| 3 (3.1 à 3.5) | Carte façon Sky Guide : vue, zoom, horizon, panneaux, constellations, illustrations | fait |
| 4.1 et 4.2 | Appareil : API, simulateur, bouton « Pointer », réticule | fait |
| 5 | Code de session pour protéger le pilotage du bras | fait |
| 6 (6.1 à 6.4) | Suivi continu, ISS, trajectoires longues, position GPS, position partagée par le navigateur | fait |
| 7 | Événements visibles à l'œil nu (phases, pluies d'étoiles filantes, éclipses, ISS) | fait |
| 8 (8.1 à 8.4) | Fiche complète, événements « principaux », sources en temps réel (aurores, comètes), point du ciel au toucher, filtres | fait |
| 8.5 et 9 | Visite guidée, journal d'observation | fait |
| 10 et 10 bis | Contenu vérifié (16 fiches), Soleil et ciel profond, dessinés à leur vraie taille | fait |
| 11 et 12 | Wi-Fi de l'ESP32, appli installable (PWA) et notifications | **à faire** |
| 13 | Connexion au vrai matériel, GPS réel | **à faire** |
| 14.1 | Durcissement serveur : clé secrète hors du code, mode production, refus du Soleil, sauvegardes | fait |
| 14.1 bis | Interface simplifiée (calques, horaires de la visite, historique) | fait |
| 14.2 | HTTPS (dépend de la machine qui fera serveur à demeure) | **à faire** |


## Installer et lancer l'appli chez toi

Le projet vit dans le dossier `Application/Appli_Index_Stellaire/` du dépôt (pas à la racine).

### Sur ton PC

1. Installer **Python 3.12+** et **Git**.
2. Récupérer le projet :
   ```
   git clone git@github.com:CaptainDJMax/2627_Projet3AMSC_Index_Stellaire.git
   cd 2627_Projet3AMSC_Index_Stellaire/Application/Appli_Index_Stellaire
   ```
3. Créer l'environnement virtuel puis l'activer :
   ```
   python -m venv venv

   source venv/bin/activate       #Linux
   ```
4. Installer les dépendances : `pip install -r requirements.txt`
5. Préparer la base et charger les astres (le contenu arrive par Git, pas besoin de le ressaisir) :
   ```
   python manage.py migrate
   python manage.py importer_contenu
   ```
6. Créer un compte admin, pour accéder à `/admin` : `python manage.py createsuperuser`
7. **Code de pilotage** (nouveau depuis la Partie 5) : à la racine de
   `Application/Appli_Index_Stellaire/`, crée un fichier `code_pilotage.txt` contenant le code
   de ton choix (une ligne, par exemple `123456`). Ce fichier est ignoré par Git, ne le committe
   jamais. Sans lui, regarder le ciel marche, mais « Pointer » et le reste du pilotage sont
   refusés.
8. Lancer le serveur : `python manage.py runserver`, puis ouvrir `http://127.0.0.1:8000`.
9. Simuler le bras, dans un second terminal : `python manage.py simuler_appareil`. S'il n'y a pas
   encore d'appareil en base, crée-en un dans `/admin` → « Appareils » → « Ajouter » (laisse les
   champs par défaut, enregistre) : le simulateur prend automatiquement le premier appareil
   trouvé, pas besoin de lui passer un jeton à la main.
10. Avant d'envoyer du code : `python manage.py test` doit afficher **183 tests OK**.

### Sur ton téléphone

1. Le PC qui fait tourner le serveur et le téléphone doivent être sur le même Wi-Fi.
2. Sur le PC : `python manage.py runserver 0.0.0.0:8000` (plus besoin de modifier
   `settings.py` à la main, c'est automatique tant qu'il n'y a pas de `config_locale.json`).
3. Trouve l'adresse IP de ton PC (`ipconfig`, ligne « Adresse IPv4 » de la carte Wi-Fi).
4. Sur le téléphone : ouvre `http://<ton-adresse-IP>:8000`.
5. Après une mise à jour du code, vide le cache du navigateur du téléphone (ou Ctrl+F5 sur PC),
   sinon il garde l'ancienne version. (Ce sera réglé tout seul une fois en mode production, voir
   plus bas — mais pas la peine de s'en occuper pour l'instant.)


## Ce qu'il faut faire

**Le contenu**

### 1. Tester l'appli à jour

- Le Soleil et la Lune (avec sa phase) dessinés à leur vraie taille, pareil pour quelques objets
  de ciel profond (Andromède, Orion, les Pléiades) — zoome au maximum dessus.
- Les calques, réorganisés en deux groupes (Affichage / Astres), avec une case « Ciel profond ».
- Une visite guidée avec horaires et avertissement si un astre est sous l'horizon au moment de
  l'étape.
- Le bouton 📍 pour partager ta position de navigateur.(ne focntionne pas pour le moment)
- Le pilotage qui demande maintenant un code 


### 2. Finir le contenu (presque fini)

Les 16 fiches ont leur description vérifiée et sourcée. **Il ne manque plus que deux images** :
**Bételgeuse** et **Aldébaran** (`contenu/astres/betelgeuse.json` et `aldebaran.json`, champs
`image`, `image_source`, `image_auteur`, `image_licence` encore vides). Une image Wikimedia
Commons, NASA ou ESO, avec une licence claire, suffit.

Marche à suivre (elle a un peu changé) :
1. Ajoute une ligne dans `contenu/images_sources.json` : `"betelgeuse.jpg": {"url": "<lien direct
   vers l'image>", "page": "<page où tu as vérifié l'auteur et la licence>"}`.
2. `python manage.py telecharger_images` (télécharge et réduit l'image à 1200 px de large).
3. Complète les champs `image`, `image_source` (= la même URL que `page` ci-dessus),
   `image_auteur` et `image_licence` dans le fichier JSON de l'astre.
4. `python manage.py importer_contenu`, puis vérifie la fiche dans l'appli.

`python manage.py test` vérifie automatiquement qu'une image a bien un auteur et une licence
renseignés, et que l'URL de la page de crédit correspond — une fiche mal remplie casse les tests
avant d'arriver sur le téléphone de qui que ce soit.

Si tu veux ajouter un nouvel astre plus tard (un amas, par exemple), vois « Identifiants de
calcul » plus bas pour `identifiant_skyfield`, et `ciel/apparence.py` (table `FORMES`) si tu veux
qu'il soit dessiné à sa taille réelle plutôt qu'en simple rond.

### 3. Firmware : le plus urgent

Deux choses à répercuter dans le firmware du STM32, qui n'existent pour l'instant que côté
serveur :

- **Jamais vers le Soleil.** Le serveur refuse maintenant toute commande qui ferait passer la
  cible à moins de 10° du Soleil pendant que le bras doit la suivre (erreur 422, champ
  `soleil: {separation_deg, minimum_deg}`). **C'est une sécurité physique** (caméra, laser) : le
  firmware doit faire le même contrôle lui-même, pas seulement en recevant les consignes du
  serveur. Important en particulier parce que **le STM32 calcule l'ISS lui-même** — un passage
  de l'ISS peut passer près du Soleil sans que le serveur n'ait rien calculé pour cette
  trajectoire-là. La logique de référence (angle minimum, fenêtre de temps à vérifier) est dans
  `appareil/securite.py`.
- **Position GPS.** La synchronisation de l'appareil (`/api/appareil/sync/`) accepte déjà un
  champ de position GPS envoyé par le robot ; pour l'instant rien ne l'envoie puisqu'il n'y a pas
  de vrai GPS branché. Dès que le matériel est prêt (Partie 13), c'est le morceau qui reste à
  câbler.

### 4. Connexion au vrai matériel (Partie 13)

Pas commencée : tout tourne encore avec `simuler_appareil`. Dès que le Wi-Fi de l'ESP32 et le GPS
sont prêts côté matériel, on regarde ensemble comment brancher ça à l'API existante (qui ne
devrait pas bouger beaucoup : jeton, synchronisation, trajectoire).

## Identifiants de calcul (`identifiant_skyfield`)

- **Planètes** : `mercury`, `venus`, `mars barycenter`, `jupiter barycenter`,
  `saturn barycenter`, `uranus barycenter`, `neptune barycenter`.
- **Lune** : `moon`. **Soleil** : `sun`.
- **Étoiles** : `hip:` suivi du numéro Hipparcos (Bételgeuse : `hip:27989`). Le catalogue complet
  est chargé depuis la Partie 2 : n'importe quelle étoile du catalogue fonctionne directement,
  plus besoin d'attendre que je charge quoi que ce soit.
- **Satellites** (ISS...) : `sat:` suivi du numéro NORAD (`sat:25544` pour l'ISS). Le TLE est
  retéléchargé automatiquement depuis CelesTrak.
- **Amas, galaxies, nébuleuses** : `radec:ASCENSION_DROITE,DECLINAISON` en degrés J2000 (exemple :
  `radec:10.6846,41.2692` pour la galaxie d'Andromède). C'est un point fixe du ciel : il tourne
  avec les étoiles, comme n'importe quel astre, et le bras peut le suivre.

## Travailler chacun de son côté

Chacun a sa propre base de données locale (`db.sqlite3`, jamais dans Git) ; ce qu'on partage par
Git, ce sont les fichiers du dossier `contenu/` :
```
contenu/
  astres/venus.json          un fichier par astre
  images/venus.jpg           son image, nommée comme l'astre
  images_sources.json        {url, page} de chaque image, pour telecharger_images
```

Exemple de fichier `contenu/astres/venus.json` :
```json
{
  "nom": "Vénus",
  "categorie": "planete",
  "identifiant_skyfield": "venus",
  "description": "Vénus est la deuxième planète du Système solaire… (150 caractères mini)",
  "sources": ["https://…"],
  "image": "venus.jpg",
  "image_source": "https://…",
  "image_auteur": "NASA/JPL",
  "image_licence": "Domaine public",
  "constellations": []
}
```
`categorie` : `etoile`, `planete`, `lune`, `soleil`, `amas`, `ciel_profond` ou `satellite`.

### À chaque fois qu'on bosse dessus

1. Récupérer le travail de l'autre : `git pull`, puis `python manage.py importer_contenu` (ta
   base locale se met à jour).
2. Ajouter ou modifier un astre : dans son fichier JSON (image dans `contenu/images/`, vue dans
   `images_sources.json` si tu ajoutes une image), ou dans `/admin` puis
   `python manage.py exporter_contenu`.
3. Vérifier dans l'appli, lancer `python manage.py test`, puis envoyer :
   ```
   git add contenu
   git commit -m "Contenu : Bételgeuse"
   git push
   ```

### Règles

- `db.sqlite3`, `media/`, `code_pilotage.txt` et `config_locale.json` ne vont jamais dans Git :
  propres à chaque machine.
- Un astre est reconnu par son nom : ne pas en renommer un sans prévenir.
- `importer_contenu` n'efface jamais un astre ; pour en supprimer un, on en parle.
- Deux astres ou deux images différentes : aucun conflit Git. Le même astre modifié des deux
  côtés : Git montre le conflit ligne par ligne, on choisit ensemble.
- Toujours nommer une image comme l'astre (`venus.jpg`), sinon conflit de nom possible.
- Pas de modification de `ciel/static/ciel/carte.js` ni de l'API (`/api/...`) sans en parler
  avant : le firmware et le JavaScript dépendent du format exact des réponses, un champ renommé
  casse tout.
- Une branche Git par sujet, puis on fusionne ensemble.
- Contenu : seulement des textes vérifiés et des images sous licence libre, jamais d'illustrations
  protégées (pas d'images Sky Guide, par exemple).
- La référence du projet, c'est `Application/Tuto_Django` : l'état d'avancement complet, le code
  envoyé et les décisions prises, partie par partie. Cette fiche en est un résumé pensé pour toi ;
  en cas de doute, le tuto fait foi.
