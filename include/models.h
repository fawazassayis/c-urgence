#ifndef MODELS_H
#define MODELS_H

#include <time.h>

#define MAX_NOM 50
#define MAX_TEL 20
#define MAX_SANG 5
#define MAX_TEXTE 120
#define NB_PRIORITES 4
#define MAX_BOXES 6

typedef enum {
    PRIO_CRITIQUE = 1, /* P1 - Rouge  */
    PRIO_URGENT   = 2, /* P2 - Orange */
    PRIO_MODERE   = 3, /* P3 - Jaune  */
    PRIO_MINEUR   = 4  /* P4 - Vert   */
} Priorite;

typedef enum {
    STATUT_EN_ATTENTE = 0,
    STATUT_EN_COURS   = 1,
    STATUT_TERMINE    = 2
} StatutAdmission;

typedef enum {
    BOX_REANIMATION  = 1,
    BOX_URGENCE      = 2,
    BOX_CONSULTATION = 3
} TypeBox;

typedef enum {
    ACTION_ADMISSION  = 1,
    ACTION_PRISE_SOIN = 2
} TypeActionUndo;

typedef struct {
    int id;
    char nom[MAX_NOM];
    char prenom[MAX_NOM];
    int age;
    char telephone[MAX_TEL];
    char groupe_sanguin[MAX_SANG];
    char antecedents[MAX_TEXTE];
} Patient;

typedef struct {
    int id_admission;
    int id_patient;
    char motif[MAX_TEXTE];
    Priorite priorite;
    time_t heure_arrivee;
    StatutAdmission statut;
    int escalade; /* 1 si la priorite a ete remontee automatiquement */
} Admission;

typedef struct {
    int id_dossier;
    int id_admission;
    int id_patient;
    Priorite priorite;
    int id_box;
    time_t heure_arrivee;
    time_t heure_debut_soin;
    time_t heure_fin_soin;
    char motif[MAX_TEXTE];
    char medecin[MAX_NOM];
    char diagnostic[MAX_TEXTE];
    StatutAdmission statut;
} Dossier;

typedef struct {
    int id_box;
    char nom[30];
    TypeBox type;
    int occupe;     /* 0 = libre, 1 = occupe */
    int id_dossier; /* -1 si libre */
    int id_patient; /* -1 si libre */
} BoxSoins;

typedef struct {
    TypeActionUndo type;
    Admission admission;
    int id_dossier;
    int id_box;
} ActionUndo;

typedef struct {
    int total_patients;
    int en_attente_total;
    int en_attente_par_prio[NB_PRIORITES];
    int en_cours;
    int termines;
    double temps_attente_moyen_min;
} Statistiques;

/* Arbre Binaire de Recherche (ABR) pour les patients */
typedef struct NoeudPatient {
    Patient data;
    struct NoeudPatient *gauche;
    struct NoeudPatient *droite;
} NoeudPatient;

typedef NoeudPatient *ArbrePatient;

/* File FIFO chainee pour un niveau de priorite */
typedef struct NoeudFile {
    Admission data;
    struct NoeudFile *suivant;
} NoeudFile;

typedef struct {
    NoeudFile *tete;
    NoeudFile *queue;
    int taille;
} FileUrgence;

/* Liste simplement chainee pour les dossiers de soins */
typedef struct NoeudDossier {
    Dossier data;
    struct NoeudDossier *suivant;
} NoeudDossier;

/* Pile LIFO chainee pour le moteur d'annulation (Undo) */
typedef struct NoeudPile {
    ActionUndo action;
    struct NoeudPile *suivant;
} NoeudPile;

typedef struct {
    NoeudPile *sommet;
    int taille;
} PileActions;

/* Structure centrale regroupant tout l'etat du service */
typedef struct {
    ArbrePatient patients;
    FileUrgence files[NB_PRIORITES];
    NoeudDossier *dossiers;
    BoxSoins boxes[MAX_BOXES];
    PileActions pile_undo;
    int prochain_id_patient;
    int prochain_id_admission;
    int prochain_id_dossier;
    int mode_demo_escalade; /* 1 = seuils en secondes pour tester vite en soutenance */
} SystemeUrgences;

static inline const char *priorite_label(Priorite p) {
    switch (p) {
        case PRIO_CRITIQUE: return "P1 - Critique";
        case PRIO_URGENT:   return "P2 - Urgent";
        case PRIO_MODERE:   return "P3 - Modere";
        case PRIO_MINEUR:   return "P4 - Mineur";
        default:            return "Inconnue";
    }
}

static inline const char *type_box_label(TypeBox t) {
    switch (t) {
        case BOX_REANIMATION:  return "Reanimation";
        case BOX_URGENCE:      return "Soins Urgents";
        case BOX_CONSULTATION: return "Consultation";
        default:               return "Box";
    }
}

#endif
