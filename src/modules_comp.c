#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "modules_comp.h"
#include "file_priorite.h"
#include "soins_dossiers.h"

/* Initialisation des 6 box specialises du service des urgences */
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
 * Cherche le meilleur box libre compatible avec la priorite du patient :
 *  - P1 (Critique) : uniquement Reanimation
 *  - P2 (Urgent)   : Soins Urgents en priorite, sinon Reanimation en secours
 *  - P3/P4         : Consultation en priorite, sinon Soins Urgents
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

void affecter_box(BoxSoins *box, int id_dossier, int id_patient) {
    if (box == NULL) return;
    box->occupe = 1;
    box->id_dossier = id_dossier;
    box->id_patient = id_patient;
}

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

int compter_boxes_occupes(const BoxSoins boxes[], int nb_boxes) {
    int i, n = 0;
    for (i = 0; i < nb_boxes; i++) {
        if (boxes[i].occupe) n++;
    }
    return n;
}
