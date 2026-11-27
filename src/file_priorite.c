#include <stdlib.h>
#include "file_priorite.h"

void init_files_urgence(FileUrgence files[NB_PRIORITES]) {
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        files[i].tete = NULL;
        files[i].queue = NULL;
        files[i].taille = 0;
    }
}

/* Ajoute une admission en fin de la file correspondant a sa priorite (O(1)) */
int enfiler_admission(FileUrgence files[NB_PRIORITES], Admission adm) {
    int idx = (int)adm.priorite - 1;
    if (idx < 0 || idx >= NB_PRIORITES) {
        return 0;
    }
    NoeudFile *n = (NoeudFile *)malloc(sizeof(NoeudFile));
    if (n == NULL) {
        return 0;
    }
    n->data = adm;
    n->suivant = NULL;

    if (files[idx].queue != NULL) {
        files[idx].queue->suivant = n;
    } else {
        files[idx].tete = n;
    }
    files[idx].queue = n;
    files[idx].taille++;
    return 1;
}

/* Regarde le patient le plus prioritaire (P1 -> P4) sans le retirer */
int consulter_prochain_patient(const FileUrgence files[NB_PRIORITES], Admission *out) {
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        if (files[i].tete != NULL) {
            if (out != NULL) {
                *out = files[i].tete->data;
            }
            return 1;
        }
    }
    return 0;
}

/* Retire le patient le plus prioritaire en respectant FIFO dans chaque niveau */
int defiler_prochain_patient(FileUrgence files[NB_PRIORITES], Admission *out) {
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        if (files[i].tete != NULL) {
            NoeudFile *n = files[i].tete;
            if (out != NULL) {
                *out = n->data;
            }
            files[i].tete = n->suivant;
            if (files[i].tete == NULL) {
                files[i].queue = NULL;
            }
            files[i].taille--;
            free(n);
            return 1;
        }
    }
    return 0;
}

int compter_total_attente(const FileUrgence files[NB_PRIORITES]) {
    int i, total = 0;
    for (i = 0; i < NB_PRIORITES; i++) {
        total += files[i].taille;
    }
    return total;
}

void liberer_files_urgence(FileUrgence files[NB_PRIORITES]) {
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        NoeudFile *cur = files[i].tete;
        while (cur != NULL) {
            NoeudFile *suiv = cur->suivant;
            free(cur);
            cur = suiv;
        }
        files[i].tete = NULL;
        files[i].queue = NULL;
        files[i].taille = 0;
    }
}
