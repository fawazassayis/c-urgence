#include <stdlib.h>
#include "patient_abr.h"

NoeudPatient *creer_noeud_patient(Patient p) {
    NoeudPatient *n = (NoeudPatient *)malloc(sizeof(NoeudPatient));
    if (n == NULL) {
        return NULL;
    }
    n->data = p;
    n->gauche = NULL;
    n->droite = NULL;
    return n;
}

/* Insertion recursive classique dans un ABR (cle = id du patient) */
ArbrePatient inserer_patient(ArbrePatient arbre, Patient p) {
    if (arbre == NULL) {
        return creer_noeud_patient(p);
    }
    if (p.id < arbre->data.id) {
        arbre->gauche = inserer_patient(arbre->gauche, p);
    } else if (p.id > arbre->data.id) {
        arbre->droite = inserer_patient(arbre->droite, p);
    }
    /* Si meme ID, on ignore pour eviter les doublons */
    return arbre;
}

NoeudPatient *rechercher_patient(ArbrePatient arbre, int id) {
    if (arbre == NULL || arbre->data.id == id) {
        return arbre;
    }
    if (id < arbre->data.id) {
        return rechercher_patient(arbre->gauche, id);
    }
    return rechercher_patient(arbre->droite, id);
}

int modifier_patient(ArbrePatient arbre, Patient p) {
    NoeudPatient *n = rechercher_patient(arbre, p.id);
    if (n == NULL) {
        return 0;
    }
    n->data = p;
    return 1;
}

/* Parcours infixe (G-N-D) pour obtenir les patients tries par ID croissant */
void parcours_infixe_patients(ArbrePatient arbre, PatientCallback cb, void *user_data) {
    if (arbre == NULL || cb == NULL) {
        return;
    }
    parcours_infixe_patients(arbre->gauche, cb, user_data);
    cb(&arbre->data, user_data);
    parcours_infixe_patients(arbre->droite, cb, user_data);
}

int taille_arbre_patients(ArbrePatient arbre) {
    if (arbre == NULL) {
        return 0;
    }
    return 1 + taille_arbre_patients(arbre->gauche) + taille_arbre_patients(arbre->droite);
}
