/*
 * models.h : toutes les structures et constantes partagees par les modules.
 * On centralise tout ici pour eviter les inclusions croisees compliquees.
 */
#ifndef MODELS_H
#define MODELS_H

#include <time.h>

/* Tailles max des chaines de caracteres (avec le '\0' final) */
#define MAX_NOM 50
#define MAX_TEL 20
#define MAX_SANG 5
#define MAX_TEXTE 120
#define NB_PRIORITES 4
#define MAX_BOXES 6

/* Niveaux de gravite au triage : plus le chiffre est petit, plus c'est urgent */
typedef enum {
    PRIO_CRITIQUE = 1, /* P1 - Rouge (urgence vitale) */
    PRIO_URGENT   = 2, /* P2 - Orange */
    PRIO_MODERE   = 3, /* P3 - Jaune */
    PRIO_MINEUR   = 4  /* P4 - Vert */
} Priorite;

/* Suivi de l'etat d'un patient depuis son arrivee jusqu'a sa sortie */
typedef enum {
    STATUT_EN_ATTENTE = 0,
    STATUT_EN_COURS   = 1,
    STATUT_TERMINE    = 2
} StatutAdmission;

/* Les 3 categories de salles disponibles dans le service */
typedef enum {
    BOX_REANIMATION  = 1,
    BOX_URGENCE      = 2,
    BOX_CONSULTATION = 3
} TypeBox;

/* Les deux types d'actions qu'on peut annuler avec le bouton Undo */
typedef enum {
    ACTION_ADMISSION  = 1,
    ACTION_PRISE_SOIN = 2
} TypeActionUndo;

/* Decision prise pour le patient quand on cloture son soin */
typedef enum {
    SORTIE_DOMICILE        = 1, /* Retour a domicile */
    SORTIE_HOSPITALISATION = 2, /* Hospitalisation dans un service */
    SORTIE_TRANSFERT       = 3, /* Transfert vers un autre etablissement */
    SORTIE_OBSERVATION     = 4  /* Mise en observation / surveillance */
} OrientationSortie;

#define NB_ORIENTATIONS 4

/* Fiche identite + infos medicales de base d'un patient */
typedef struct {
    int id;
    char nom[MAX_NOM];
    char prenom[MAX_NOM];
    int age;
    char telephone[MAX_TEL];
    char groupe_sanguin[MAX_SANG];
    char antecedents[MAX_TEXTE];
} Patient;

/* Ticket d'entree mis dans une des 4 files d'attente */
typedef struct {
    int id_admission;
    int id_patient;
    char motif[MAX_TEXTE];
    Priorite priorite;
    time_t heure_arrivee; /* vraie heure d'arrivee, on ne la change jamais meme si escalade */
    time_t heure_niveau;  /* heure d'entree dans la priorite actuelle (pour le chrono d'escalade) */
    StatutAdmission statut;
    int escalade; /* passe a 1 si le patient a ete remonte automatiquement */
} Admission;

/* Dossier cree des qu'un patient rentre dans un box de soins */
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
    char prescription[MAX_TEXTE];
    OrientationSortie orientation;
    StatutAdmission statut;
} Dossier;

/* Etat d'un box (occupe ou libre, et par quel patient/dossier) */
typedef struct {
    int id_box;
    char nom[30];
    TypeBox type;
    int occupe;     /* 0 = libre, 1 = occupe */
    int id_dossier; /* -1 quand le box est vide */
    int id_patient; /* -1 quand le box est vide */
} BoxSoins;

/* Sauvegarde d'une action pour pouvoir la defaire en O(1) avec la pile */
typedef struct {
    TypeActionUndo type;
    Admission admission;
    int id_dossier;
    int id_box;
} ActionUndo;

/* Petit resume calcule a la volee pour le tableau de bord et le rapport */
typedef struct {
    int total_patients;
    int en_attente_total;
    int en_attente_par_prio[NB_PRIORITES];
    int en_cours;
    int termines;
    int sorties_par_type[NB_ORIENTATIONS];
    double temps_attente_moyen_min;
} Statistiques;

/* Noeud de l'Arbre Binaire de Recherche (trie par id du patient) */
typedef struct NoeudPatient {
    Patient data;
    struct NoeudPatient *gauche;
    struct NoeudPatient *droite;
} NoeudPatient;

typedef NoeudPatient *ArbrePatient;

/* Maillon d'une file FIFO d'attente */
typedef struct NoeudFile {
    Admission data;
    struct NoeudFile *suivant;
} NoeudFile;

/* File avec pointeur tete + queue pour enfiler et defiler en O(1) */
typedef struct {
    NoeudFile *tete;
    NoeudFile *queue;
    int taille;
} FileUrgence;

/* Maillon de la liste chainee des dossiers medicaux */
typedef struct NoeudDossier {
    Dossier data;
    struct NoeudDossier *suivant;
} NoeudDossier;

/* Maillon de la pile LIFO pour l'historique d'annulation */
typedef struct NoeudPile {
    ActionUndo action;
    struct NoeudPile *suivant;
} NoeudPile;

typedef struct {
    NoeudPile *sommet;
    int taille;
} PileActions;

/* Structure principale : elle regroupe tout l'etat de l'application en memoire */
typedef struct {
    ArbrePatient patients;
    FileUrgence files[NB_PRIORITES];
    NoeudDossier *dossiers;
    BoxSoins boxes[MAX_BOXES];
    PileActions pile_undo;
    int prochain_id_patient;
    int prochain_id_admission;
    int prochain_id_dossier;
    int mode_demo_escalade; /* 1 = seuils en secondes pour montrer l'escalade vite en soutenance */
} SystemeUrgences;

/* Petits helpers pour transformer les enums en texte lisible dans l'interface */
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

static inline const char *orientation_label(OrientationSortie o) {
    switch (o) {
        case SORTIE_DOMICILE:        return "Retour a domicile";
        case SORTIE_HOSPITALISATION: return "Hospitalisation";
        case SORTIE_TRANSFERT:       return "Transfert";
        case SORTIE_OBSERVATION:     return "Observation";
        default:                     return "En cours";
    }
}

#endif
