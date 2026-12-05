# Gestion des Urgences Hospitalieres (ENSI - II1)

Application modulaire en langage C avec interface graphique **GTK 3** realisee dans le cadre du module *Programmation C Avancee (2026-2027)* a l'ENSI.

## Objectif du projet

Permettre au personnel d'un service d'urgences de suivre le parcours complet d'un patient : enregistrement, triage par niveau de priorite (`P1` a `P4`), affectation a un box de soins adapte, cloture du dossier medical et suivi des statistiques en temps reel.

## Architecture modulaire

```text
urgences-ensi/
├── Makefile
├── assets/
│   └── frankenstein.jpg      # Icone de la fenetre et de l'en-tete
├── include/
│   ├── models.h              # Structures de donnees (Patient, Admission, Dossier, Box, ActionUndo)
│   ├── patient_abr.h         # Module 1 : Gestion des patients (ABR)
│   ├── file_priorite.h       # Modules 2 & 3 : Admissions & 4 files FIFO de priorite
│   ├── soins_dossiers.h      # Modules 4 & 5 : Prises en charge, dossiers, stats & fichiers
│   ├── modules_comp.h        # Modules complementaires 1 & 2
│   └── ui_gtk.h              # Interface graphique GTK 3
├── src/                      # Implementations correspondantes + main.c
└── tests/                    # Tests unitaires backend (sans GTK)
```

## Justification des structures de donnees

| Module | Structure choisie | Pourquoi ce choix ? |
| :--- | :--- | :--- |
| **Patients** | Arbre Binaire de Recherche (ABR) | Recherche, insertion et suppression par `id` en $O(\log n)$ en moyenne ; le parcours infixe fournit directement la liste triee. |
| **File d'attente** | Tableau de 4 files FIFO chainees | Enfilage et defilage en $O(1)$ (`tete`/`queue`), strict respect des priorites (`P1 -> P4`) et equite FIFO au sein d'un meme niveau. |
| **Dossiers** | Liste simplement chainee | Nombre de dossiers inconnu a l'avance ; insertion dynamique en $O(1)$ sans limite fixe. |
| **Historique Undo** | Pile LIFO chainee | Permet d'annuler la derniere action reversible (admission ou mise en soin) en $O(1)$. |
| **Persistance** | Fichiers binaires (`.dat`) + Texte (`.txt`) | Sauvegarde directe des `struct` (`fwrite`/`fread`) en parcours prefixe pour conserver la forme de l'ABR + rapport lisible (`fprintf`). |

## Modules complementaires concus

### 1. Escalade automatique des priorites (Anti-famine) & Moniteur de saturation
* **Besoin :** En periode de forte affluence, les patients `P3`/`P4` risquent d'attendre indefiniment et l'equipe manque d'un indicateur global de surcharge.
* **Fonctionnement :** Un timer GTK verifie periodiquement le temps d'attente (`difftime`). Au-dela des seuils definis (`P4->P3`, `P3->P2`, `P2->P1`), le noeud est detache et re-chaine dynamiquement dans la file superieure. Un indice de saturation (0 a 100%) adapte la couleur du bandeau (`NORMAL`, `TENDU`, `CRITIQUE`).
* **Astuce soutenance :** Une case *Mode demo* dans le tableau de bord ramene les seuils a 10/15/20 secondes pour demontrer l'escalade en direct.

### 2. Affectation intelligente des box de soins & Moteur d'annulation (Undo)
* **Besoin :** Un cas `P1 Critique` necessite obligatoirement un box de *Reanimation*, et les erreurs de saisie en urgence doivent pouvoir etre annulees proprement.
* **Fonctionnement :** 6 box types (`Reanimation`, `Soins Urgents`, `Consultation`) sont alloues selon la compatibilite de priorite. Chaque admission ou prise en charge est empilee sur une pile LIFO (`PileActions`) afin que le bouton **Annuler** libere le box et replace le patient en tete de sa file.

## Compilation et execution

### macOS (Homebrew)
```bash
brew install gtk+3 pkg-config
make
./urgences_app
```

### Linux (Ubuntu / Debian)
```bash
sudo apt install build-essential libgtk-3-dev pkg-config
make
./urgences_app
```

### Windows (MSYS2 / UCRT64)
1. Installer [MSYS2](https://www.msys2.org/) puis ouvrir le terminal **MSYS2 UCRT64**.
2. Installer `gcc`, `make`, `pkg-config` et GTK 3 puis compiler et lancer :
```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-gtk3 mingw-w64-ucrt-x86_64-pkgconf make
make
./urgences_app.exe
```

### Tester uniquement la logique C (sans GTK)
```bash
make test
```

## Repartition de l'equipe

* **Fawaz Assayis (`fawazassayis`)** : Architecture du projet, `models.h`, `Makefile`, interface graphique GTK 3 (`ui_gtk.c` avec rendu natif Cairo + Pango Markup), Modules complementaires 1 & 2 (Escalade/Saturation & Box/Pile Undo) et integration `main.c`.
* **Sarra Ben Salem (`sarrabensalem517`)** : Module Patients (ABR), Admissions & 4 files de priorite et documentation architecture.
* **Tesnime Tebourbi (`Tesnimetebourbi2005`)** : Prises en charge, liste chainee des dossiers, statistiques, fichiers binaires/texte, tests et guide d'execution.
