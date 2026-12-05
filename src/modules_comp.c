#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "modules_comp.h"
#include "file_priorite.h"
#include "soins_dossiers.h"

/* Prepare les 6 box du service avec leurs noms et leurs specialites */
void init_boxes(BoxSoins boxes[MAX_BOXES]) {
    const char *noms[MAX_BOXES] = {
        "Box 1 - Reanimation A",
        "Box 2 - Reanimation B",
        "Box 3 - Soins Urgents 1",
        "Box 4 - Soins Urgents 2",
        "Box 5 - Consultation 1",
        "Box 6 - Consultation 2"
    };
    TypeBox types[MAX_BOXES] = {
        BOX_REANIMATION, BOX_REANIMATION,
        BOX_URGENCE,     BOX_URGENCE,
        BOX_CONSULTATION, BOX_CONSULTATION
    };

    int i;
    for (i = 0; i < MAX_BOXES; i++) {
        boxes[i].id_box = i + 1;
        strncpy(boxes[i].nom, noms[i], sizeof(boxes[i].nom) - 1);
        boxes[i].nom[sizeof(boxes[i].nom) - 1] = '\0';
        boxes[i].type = types[i];
        boxes[i].occupe = 0;
        boxes[i].id_dossier = -1;
        boxes[i].id_patient = -1;
    }
}

/*
 * Trouve un box libre adapte a la gravite du patient :
 * - P1 (Critique) : obligatoirement un box de Reanimation
 * - P2 (Urgent)   : Soins Urgents d'abord, sinon Reanimation s'il en reste un libre
 * - P3 / P4       : Consultation d'abord, sinon Soins Urgents en depannage
 */
int trouver_box_compatible(const BoxSoins boxes[], int nb_boxes, Priorite p) {
    int i;
    TypeBox prefere = BOX_CONSULTATION;
    TypeBox secours = BOX_URGENCE;

    if (p == PRIO_CRITIQUE) {
        prefere = BOX_REANIMATION;
        secours = BOX_REANIMATION;
    } else if (p == PRIO_URGENT) {
        prefere = BOX_URGENCE;
        secours = BOX_REANIMATION;
    }

    for (i = 0; i < nb_boxes; i++) {
        if (!boxes[i].occupe && boxes[i].type == prefere) {
            return i;
        }
    }
    if (secours != prefere) {
        for (i = 0; i < nb_boxes; i++) {
            if (!boxes[i].occupe && boxes[i].type == secours) {
                return i;
            }
        }
    }
    return -1;
}

/* Marque un box comme occupe par un dossier/patient */
void affecter_box(BoxSoins *box, int id_dossier, int id_patient) {
    if (box == NULL) return;
    box->occupe = 1;
    box->id_dossier = id_dossier;
    box->id_patient = id_patient;
}

/* Remet le box a l'etat libre une fois le soin termine ou annule */
void liberer_box(BoxSoins boxes[], int nb_boxes, int id_box) {
    int i;
    for (i = 0; i < nb_boxes; i++) {
        if (boxes[i].id_box == id_box) {
            boxes[i].occupe = 0;
            boxes[i].id_dossier = -1;
            boxes[i].id_patient = -1;
            return;
        }
    }
}

/* Compte combien de box sont pris en ce moment */
int compter_boxes_occupes(const BoxSoins boxes[], int nb_boxes) {
    int i, n = 0;
    for (i = 0; i < nb_boxes; i++) {
        if (boxes[i].occupe) n++;
    }
    return n;
}

/*
 * Escalade automatique (anti-famine) pour eviter qu'un P3/P4 attende des heures :
 * - En vrai : P4->P3 apres 30 min, P3->P2 apres 20 min, P2->P1 apres 10 min
 * - En mode demo : 20s, 15s, 10s pour pouvoir montrer le mecanisme en direct en soutenance
 */
int verifier_et_escalader(FileUrgence files[NB_PRIORITES], time_t maintenant, int mode_demo) {
    const double seuils_reel[NB_PRIORITES] = {0.0, 600.0, 1200.0, 1800.0};
    const double seuils_demo[NB_PRIORITES] = {0.0, 10.0,  15.0,   20.0};
    const double *seuils = mode_demo ? seuils_demo : seuils_reel;

    int nb_escalades = 0;
    int i;
    /* On commence par P2 (indice 1) jusqu'a P4 (indice 3), P1 ne monte pas plus haut */
    for (i = 1; i < NB_PRIORITES; i++) {
        NoeudFile *prec = NULL;
        NoeudFile *cur = files[i].tete;
        while (cur != NULL) {
            NoeudFile *suiv = cur->suivant; /* on sauvegarde suivant avant de detacher cur */
            time_t ref = (cur->data.heure_niveau > 0) ? cur->data.heure_niveau : cur->data.heure_arrivee;
            double attente = difftime(maintenant, ref);
            if (attente >= seuils[i] && seuils[i] > 0.0) {
                promouvoir_noeud_file(files, i, prec, cur, maintenant);
                nb_escalades++;
            } else {
                prec = cur;
            }
            cur = suiv;
        }
    }
    return nb_escalades;
}

/*
 * Calcule le taux de saturation du service entre 0% et 100% :
 * 60% vient des box occupes et 40% des files (10 personnes en attente = max).
 * niveau_alerte : 0 = NORMAL, 1 = TENDU (>=60%), 2 = CRITIQUE (>=85% ou >=3 cas P1 qui attendent).
 */
float calculer_saturation(const FileUrgence files[NB_PRIORITES], const BoxSoins boxes[], int nb_boxes, int *niveau_alerte) {
    int occupes = compter_boxes_occupes(boxes, nb_boxes);
    int attente = compter_total_attente(files);

    float ratio_box = (nb_boxes > 0) ? ((float)occupes / (float)nb_boxes) : 0.0f;
    float ratio_file = (float)attente / 10.0f; /* a partir de 10 en attente on considere la file saturee */
    if (ratio_file > 1.0f) ratio_file = 1.0f;

    float sat = (ratio_box * 60.0f) + (ratio_file * 40.0f);
    if (sat > 100.0f) sat = 100.0f;

    if (niveau_alerte != NULL) {
        if (sat >= 85.0f || files[0].taille >= 3) {
            *niveau_alerte = 2; /* CRITIQUE */
        } else if (sat >= 60.0f) {
            *niveau_alerte = 1; /* TENDU */
        } else {
            *niveau_alerte = 0; /* NORMAL */
        }
    }
    return sat;
}

/* --- Pile LIFO chainee pour le bouton Annuler (Undo) --- */
void pile_init(PileActions *p) {
    p->sommet = NULL;
    p->taille = 0;
}

/* Empile une action au sommet (en O(1)) */
int pile_push(PileActions *p, ActionUndo action) {
    NoeudPile *n = (NoeudPile *)malloc(sizeof(NoeudPile));
    if (n == NULL) {
        return 0;
    }
    n->action = action;
    n->suivant = p->sommet;
    p->sommet = n;
    p->taille++;
    return 1;
}

/* Depile la derniere action en date (O(1)) */
int pile_pop(PileActions *p, ActionUndo *out) {
    if (p->sommet == NULL) {
        return 0;
    }
    NoeudPile *n = p->sommet;
    if (out != NULL) {
        *out = n->action;
    }
    p->sommet = n->suivant;
    p->taille--;
    free(n);
    return 1;
}

void pile_liberer(PileActions *p) {
    ActionUndo tmp;
    while (pile_pop(p, &tmp)) {
        /* On depile tout jusqu'a vider */
    }
}

/* Defait la derniere action reversible (admission ou entree en box encore en cours) */
int annuler_derniere_action(SystemeUrgences *sys, char *message_out, int taille_msg) {
    int has_msg = (message_out != NULL && taille_msg > 0);
    ActionUndo act;
    if (!pile_pop(&sys->pile_undo, &act)) {
        if (has_msg) snprintf(message_out, (size_t)taille_msg, "Aucune action a annuler.");
        return 0;
    }

    if (act.type == ACTION_ADMISSION) {
        if (retirer_admission_par_id(sys->files, act.admission.id_admission)) {
            if (has_msg) {
                snprintf(message_out, (size_t)taille_msg, "Admission #%d annulee et retiree de la file.", act.admission.id_admission);
            }
            return 1;
        }
        if (has_msg) {
            snprintf(message_out, (size_t)taille_msg, "Impossible d'annuler : admission #%d deja prise en charge.", act.admission.id_admission);
        }
        return 0;
    } else if (act.type == ACTION_PRISE_SOIN) {
        NoeudDossier *nd = trouver_dossier(sys->dossiers, act.id_dossier);
        if (nd == NULL || nd->data.statut != STATUT_EN_COURS) {
            if (has_msg) {
                snprintf(message_out, (size_t)taille_msg, "Impossible d'annuler : le dossier #%d est deja termine.", act.id_dossier);
            }
            return 0;
        }
        if (!enfiler_en_tete(sys->files, act.admission)) {
            if (has_msg) {
                snprintf(message_out, (size_t)taille_msg, "Erreur memoire lors de l'annulation du dossier #%d.", act.id_dossier);
            }
            return 0;
        }
        liberer_box(sys->boxes, MAX_BOXES, act.id_box);
        supprimer_dossier_par_id(&sys->dossiers, act.id_dossier);
        if (has_msg) {
            snprintf(message_out, (size_t)taille_msg, "Prise en charge #%d annulee : patient replace en tete de file.", act.id_dossier);
        }
        return 1;
    }

    return 0;
}
