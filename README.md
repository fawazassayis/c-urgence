# Gestion des Urgences Hospitalieres (ENSI - II1)

Application modulaire en langage C avec interface graphique **GTK 3** realisee dans le cadre du module *Programmation C Avancee (2026-2027)* a l'ENSI.

## Objectif du projet

Permettre au personnel d'un service d'urgences de suivre le parcours complet d'un patient : enregistrement, triage par niveau de priorite (`P1` a `P4`), affectation a un box de soins adapte, cloture du dossier medical et suivi des statistiques en temps reel.

## Architecture modulaire

```text
urgences-ensi/
├── Makefile
├── include/
│   ├── models.h              # Structures de donnees (Patient, Admission, Dossier, Box, ActionUndo)
│   ├── patient_abr.h         # Module 1 : Gestion des patients (ABR)
│   ├── file_priorite.h       # Modules 2 & 3 : Admissions & 4 files FIFO de priorite
│   ├── soins_dossiers.h      # Modules 4 & 5 : Prises en charge, dossiers, stats & fichiers
│   ├── modules_comp.h        # Modules complementaires 1 & 2
│   └── ui_gtk.h              # Interface graphique GTK 3
└── src/                      # Implementations correspondantes + main.c
```

## Justification des structures de donnees

| Module | Structure choisie | Pourquoi ce choix ? |
| :--- | :--- | :--- |
| **Patients** | Arbre Binaire de Recherche (ABR) | Recherche, insertion et suppression par `id` en $O(\log n)$ en moyenne ; le parcours infixe fournit directement la liste triee. |
| **File d'attente** | Tableau de 4 files FIFO chainees | Enfilage et defilage en $O(1)$ (`tete`/`queue`), strict respect des priorites (`P1 -> P4`) et equite FIFO au sein d'un meme niveau. |
| **Dossiers** | Liste simplement chainee | Nombre de dossiers inconnu a l'avance ; insertion dynamique en $O(1)$ sans limite fixe. |
| **Historique Undo** | Pile LIFO chainee | Permet d'annuler la derniere action reversible (admission ou mise en soin) en $O(1)$. |
| **Persistance** | Fichiers binaires (`.dat`) + Texte (`.txt`) | Sauvegarde directe des `struct` (`fwrite`/`fread`) en parcours prefixe pour conserver la forme de l'ABR + rapport lisible (`fprintf`). |
