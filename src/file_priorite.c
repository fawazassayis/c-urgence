#include <stdlib.h>
#include "file_priorite.h"

/* Met les 4 files a vide au depart */
void init_files_urgence(FileUrgence files[NB_PRIORITES]) {
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        files[i].tete = NULL;
        files[i].queue = NULL;
        files[i].taille = 0;
    }
}

/* Helpers internes pour attacher en fin de file et detacher un maillon sans dupliquer les pointeurs tete/queue */
static void attacher_fin_file(FileUrgence *f, NoeudFile *n) {
    n->suivant = NULL;
    if (f->queue != NULL) {
        f->queue->suivant = n;
    } else {
        f->tete = n;
    }
    f->queue = n;
    f->taille++;
}

static void detacher_noeud_file(FileUrgence *f, NoeudFile *prec, NoeudFile *cur) {
    if (prec == NULL) {
        f->tete = cur->suivant;
    } else {
        prec->suivant = cur->suivant;
    }
    if (cur == f->queue) {
        f->queue = prec;
    }
    f->taille--;
}

/* Enfile une admission a la fin de la file de sa priorite (en O(1) grace au pointeur queue) */
int enfiler_admission(FileUrgence files[NB_PRIORITES], Admission adm) {
    int idx = (int)adm.priorite - 1; /* P1 -> case 0, P4 -> case 3 */
    if (idx < 0 || idx >= NB_PRIORITES) {
        return 0;
    }
    NoeudFile *n = (NoeudFile *)malloc(sizeof(NoeudFile));
    if (n == NULL) {
        return 0;
    }
    n->data = adm;
    attacher_fin_file(&files[idx], n);
    return 1;
}

/* Jette un oeil au prochain patient (de P1 vers P4) sans le sortir de la file */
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

/* Sort le patient le plus prioritaire en respectant l'ordre d'arrivee (FIFO) dans son niveau */
int defiler_prochain_patient(FileUrgence files[NB_PRIORITES], Admission *out) {
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        if (files[i].tete != NULL) {
            return defiler_priorite(files, (Priorite)(i + 1), out);
        }
    }
    return 0;
}

/* Defile directement la tete d'une priorite precise (utile quand les box rea sont pleins) */
int defiler_priorite(FileUrgence files[NB_PRIORITES], Priorite p, Admission *out) {
    int idx = (int)p - 1;
    if (idx < 0 || idx >= NB_PRIORITES || files[idx].tete == NULL) {
        return 0;
    }
    NoeudFile *n = files[idx].tete;
    if (out != NULL) {
        *out = n->data;
    }
    files[idx].tete = n->suivant;
    if (files[idx].tete == NULL) {
        files[idx].queue = NULL;
    }
    files[idx].taille--;
    free(n);
    return 1;
}

/* Compte tous les patients qui attendent dans les 4 files */
int compter_total_attente(const FileUrgence files[NB_PRIORITES]) {
    int i, total = 0;
    for (i = 0; i < NB_PRIORITES; i++) {
        total += files[i].taille;
    }
    return total;
}

/* Vide et libere tous les maillons des 4 files avant de fermer le programme */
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

/* Remet une admission tout devant sa file (pratique quand on annule une mise en soin avec Undo) */
int enfiler_en_tete(FileUrgence files[NB_PRIORITES], Admission adm) {
    int idx = (int)adm.priorite - 1;
    if (idx < 0 || idx >= NB_PRIORITES) {
        return 0;
    }
    NoeudFile *n = (NoeudFile *)malloc(sizeof(NoeudFile));
    if (n == NULL) {
        return 0;
    }
    n->data = adm;
    n->suivant = files[idx].tete;
    files[idx].tete = n;
    if (files[idx].queue == NULL) {
        files[idx].queue = n;
    }
    files[idx].taille++;
    return 1;
}

/* Cherche si le patient attend deja quelque part pour eviter de l'admettre deux fois */
int patient_est_en_attente(const FileUrgence files[NB_PRIORITES], int id_patient) {
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        NoeudFile *cur = files[i].tete;
        while (cur != NULL) {
            if (cur->data.id_patient == id_patient) {
                return 1;
            }
            cur = cur->suivant;
        }
    }
    return 0;
}

/* Enleve une admission precise en la cherchant par son id (pour Undo ou retrait manuel) */
int retirer_admission_par_id(FileUrgence files[NB_PRIORITES], int id_admission) {
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        NoeudFile *prec = NULL;
        NoeudFile *cur = files[i].tete;
        while (cur != NULL) {
            if (cur->data.id_admission == id_admission) {
                detacher_noeud_file(&files[i], prec, cur);
                free(cur);
                return 1;
            }
            prec = cur;
            cur = cur->suivant;
        }
    }
    return 0;
}

/* Detache le maillon cur de la file idx et le raccroche a la fin de la file du dessus (idx - 1) */
void promouvoir_noeud_file(FileUrgence files[NB_PRIORITES], int idx, NoeudFile *prec, NoeudFile *cur, time_t maintenant) {
    if (idx <= 0 || idx >= NB_PRIORITES || cur == NULL) {
        return;
    }
    detacher_noeud_file(&files[idx], prec, cur);

    /* idx correspond a la priorite superieure (ex: file idx=2 c'est P3, donc (Priorite)2 = P2) */
    cur->data.priorite = (Priorite)idx;
    cur->data.escalade = 1;
    cur->data.heure_niveau = maintenant; /* on repart de zero pour le palier suivant sans toucher heure_arrivee */
    attacher_fin_file(&files[idx - 1], cur);
}

/* Permet a l'utilisateur de monter manuellement un patient d'un cran dans les priorites */
int escalader_admission_par_id(FileUrgence files[NB_PRIORITES], int id_admission, time_t maintenant) {
    int i;
    for (i = 1; i < NB_PRIORITES; i++) {
        NoeudFile *prec = NULL;
        NoeudFile *cur = files[i].tete;
        while (cur != NULL) {
            if (cur->data.id_admission == id_admission) {
                promouvoir_noeud_file(files, i, prec, cur, maintenant);
                return 1;
            }
            prec = cur;
            cur = cur->suivant;
        }
    }
    return 0;
}
