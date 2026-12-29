#!/bin/sh
# À lancer une fois sur le Raspberry Pi, depuis ce dossier :  sh installer_heure.sh
# Installe le script de mise à l'heure et autorise le service (utilisateur courant) à le lancer
# avec sudo, sans mot de passe, et rien d'autre.
set -eu
ICI=$(cd "$(dirname "$0")" && pwd)
UTILISATEUR="${1:-$(id -un)}"

sudo install -o root -g root -m 755 "$ICI/index-stellaire-heure" /usr/local/sbin/index-stellaire-heure
echo "$UTILISATEUR ALL=(root) NOPASSWD: /usr/local/sbin/index-stellaire-heure" \
  | sudo tee /etc/sudoers.d/index-stellaire-heure > /dev/null
sudo chmod 440 /etc/sudoers.d/index-stellaire-heure
sudo visudo -cf /etc/sudoers.d/index-stellaire-heure
echo "OK : $UTILISATEUR peut régler l'heure par /usr/local/sbin/index-stellaire-heure"
echo "Pense à ajouter \"regler_horloge\": true dans config_locale.json, puis :"
echo "  sudo systemctl restart index-stellaire"
