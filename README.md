# Diagnostic vibratoire de moteur sur STM32MP1

Ce démonstrateur classe des signaux vibratoires sur une carte STM32MP157F-DK2. Un PC rejoue six voies issues du jeu de données MAFAULDA. La carte calcule les indicateurs, identifie l’état de la machine et affiche le diagnostic sur son écran tactile. Une fois le réseau local établi, le traitement fonctionne sans accès à Internet.

Les cinq classes sont le fonctionnement normal, le balourd, le désalignement horizontal, le désalignement vertical et les défauts de roulement étudiés sur le palier 1 (`underhang`).

## Démonstration

Démonstration du diagnostic vibratoire sur STM32MP1, classification des états du moteur, visualisation des signaux, analyse fréquentielle et supervision tactile.

https://github.com/user-attachments/assets/48fa94ce-b74f-4d76-9bf0-6cbae2932edc

## Du signal au diagnostic

1. **PC · C++17** — L’émetteur envoie les données par TCP. Une fenêtre contient 4 096 échantillons par voie à 12,8 kHz, soit 320 ms de signal réparties en 128 trames.
2. **Cortex-A7 · Linux** — Le serveur reçoit les trames et dialogue avec le Cortex-M4 via RPMsg et OpenAMP.
3. **Cortex-M4 · C et FreeRTOS** — Le firmware calcule 12 indicateurs par axe, dont la valeur efficace, le facteur de crête, la fréquence dominante et la répartition de l’énergie dans cinq bandes. La FFT utilise CMSIS-DSP.
4. **Cortex-A7 · C++17** — Le programme normalise les 72 indicateurs et exécute un SVM à noyau RBF. L’interface GTK affiche le diagnostic sous Weston. Le journal distingue les décisions, les rejets et les interruptions.

## Essayer sur PC sans carte

Depuis la racine du dépôt, sous Linux ou Ubuntu 24.04 dans WSL, prévoir Bash, Python 3 et G++ avec prise en charge de C++17.

```bash
bash scripts/test_simulation.sh
```

Le bilan attendu comprend 4 contrôles de l’analyse Weston, 4 essais TCP avec M4 simulé et 7 scénarios de non-régression. Les injections couvrent notamment une erreur CRC, une séquence obsolète et une absence de réponse RPMsg.

### Vérification du modèle temporel

```bash
python3 -m venv .venv
.venv/bin/python -m pip install -r tests/verification_formelle/requirements.txt
.venv/bin/python tests/verification_formelle/temps.py
```

Les cinq contrôles pySMT/Z3 explorent les conditions de dépassement de 200 ms. Dans le modèle additif, borner le DSP à 60 ms, l’inférence à 40 ms et le reste de la chaîne à 100 ms suffit à respecter ce délai. Ces bornes restent des hypothèses. Le solveur ne démontre aucun temps maximal d’exécution du firmware.

## Reproduire le banc complet

La compilation croisée et la réanalyse des mesures nécessitent des fichiers locaux exclus du dépôt. Le clonage seul permet d’exécuter les simulations ci-dessus.

| Chemin local | Contenu à fournir |
|---|---|
| `.local/STM32CubeMP1/` | SDK ST avec l’exemple OpenAMP FreeRTOS de la DK2 et CMSIS-DSP |
| `.local/headers/` et `.local/sysroot/` | En-têtes et bibliothèques ARM compatibles avec GTK 3, Wayland et la cible OpenSTLinux |
| `.local/references/` | `essai.bin`, `refs.hpp` et `svm.bin` du même jeu de référence |
| `.local/mesures/session-3T4JN0/` | Journaux `part-*.csv` et `weston.csv` pour la réanalyse de l’endurance |

### Vérification et compilation

Avec GCC, G++, gcov, Make, les chaînes `arm-none-eabi` et `arm-linux-gnueabihf`, exécuter depuis la racine du projet sur le PC.

```bash
bash scripts/verifier_pc.sh
make -C firmware/cortex_m4 -j2
bash application/cortex_a7/build.sh
```

Le premier script vérifie les 75 décisions de référence, lance les simulations et mesure la couverture sur PC. Il relit aussi les journaux de l’essai existant. Les deux compilations produisent le firmware `firmware/cortex_m4/build/moteur_optimisation.elf` et le paquet `application/cortex_a7/build/diagnostic.tar.gz`.

### Relecture sur la carte

Installer le firmware dans `/lib/firmware/` et extraire le paquet A7 dans un répertoire dédié. Le banc suppose que le M4 exécute ce firmware, que `/dev/ttyRPMSG0` est disponible et que Weston est actif. Le fichier `console-fonts.conf` doit être présent dans `/home/root/ihm/v64` ou dans le dossier indiqué par `IHM_DIR`

Sur la carte, depuis le répertoire extrait, remplacer l’adresse d’exemple par l’IPv4 locale de la carte.

```sh
sh endurance.sh 192.168.1.4
```

Dès que le serveur écoute sur le port 5000, lancer l’émetteur sur le PC dans les 120 secondes avec la même adresse.

```bash
cd application/cortex_a7
./build/replay build/multi.av 192.168.1.4 5000
```

La configuration par défaut de `longueur.hpp` prévoit 11 250 fenêtres. Pour reproduire la mesure de latence, conserver la vue de supervision sans mettre le flux en pause. Le serveur indique le dossier de session et le script d’endurance enregistre les ressources chaque minute.

## Organisation du dépôt

| Dossier | Rôle |
|---|---|
| `application/cortex_a7/` | Réception TCP, liaison RPMsg, SVM, interface GTK et émetteur de relecture |
| `firmware/cortex_m4/` | Tâches FreeRTOS, traitement temporel et fréquentiel, script de liaison |
| `machine_learning/` | Extraction des indicateurs, comparaison, validation et entraînement des modèles |
| `models/svm/final_v1/` | Schéma du modèle et ordre des indicateurs |
| `simulateur/` | Préparation et tests des flux simulés |
| `scripts/` | Préparation des références et exécution des contrôles PC |
| `tests/` | Intégration, couverture, performances et vérification formelle |

## Limites de validation

- Le banc utilise des enregistrements rejoués. L’évaluation sur de nouvelles acquisitions indépendantes des cinq classes est à réaliser. Le modèle final a été entraîné sur 21 570 fenêtres issues de 1 438 enregistrements.
- L’essai d’une heure laisse ouverte l’exigence d’endurance de 24 h. Les résultats montrent la version de référence testée sur carte.
- La couverture PC après nettoyage atteint 164 lignes sur 172, soit 95,35 % sur `temporel.c`, `frequentiel.c` et `model.hpp`. Ces tests utilisent une FFT de substitution et un compteur de cycles simulé
- La détection exhaustive des anomalies de séquence, le chronométrage des 20 transitions tactiles et le délai de retrait du diagnostic après perte du signal sont  à documenter sur cible.
