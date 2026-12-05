#include <stdlib.h>
#include "patient_abr.h"

/* Alloue un nouveau noeud feuille pour stocker un patient */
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

/* Insertion recursive classique dans l'ABR : on compare sur l'id du patient */
ArbrePatient inserer_patient(ArbrePatient arbre, Patient p) {
    if (arbre == NULL) {
        return creer_noeud_patient(p);
    }
    if (p.id < arbre->data.id) {
        arbre->gauche = inserer_patient(arbre->gauche, p);
    } else if (p.id > arbre->data.id) {
        arbre->droite = inserer_patient(arbre->droite, p);
    }
    /* Si l'id existe deja on ne fait rien pour eviter les doublons */
    return arbre;
}

/* Cherche un patient par son id en descendant a gauche ou a droite */
NoeudPatient *rechercher_patient(ArbrePatient arbre, int id) {
    if (arbre == NULL || arbre->data.id == id) {
        return arbre;
    }
    if (id < arbre->data.id) {
        return rechercher_patient(arbre->gauche, id);
    }
    return rechercher_patient(arbre->droite, id);
}

/* Met a jour les infos d'un patient existant (on garde le meme id) */
int modifier_patient(ArbrePatient arbre, Patient p) {
    NoeudPatient *n = rechercher_patient(arbre, p.id);
    if (n == NULL) {
        return 0;
    }
    n->data = p;
    return 1;
}

/* Parcours infixe (Gauche - Noeud - Droite) : ca sort les patients tries par id croissant */
void parcours_infixe_patients(ArbrePatient arbre, PatientCallback cb, void *user_data) {
    if (arbre == NULL || cb == NULL) {
        return;
    }
    parcours_infixe_patients(arbre->gauche, cb, user_data);
    cb(&arbre->data, user_data);
    parcours_infixe_patients(arbre->droite, cb, user_data);
}

/* Compte le nombre total de patients dans l'arbre */
int taille_arbre_patients(ArbrePatient arbre) {
    if (arbre == NULL) {
        return 0;
    }
    return 1 + taille_arbre_patients(arbre->gauche) + taille_arbre_patients(arbre->droite);
}

/* Renvoie le plus petit noeud d'un sous-arbre (toujours tout a gauche) */
static NoeudPatient *minimum_abr(ArbrePatient arbre) {
    NoeudPatient *courant = arbre;
    while (courant != NULL && courant->gauche != NULL) {
        courant = courant->gauche;
    }
    return courant;
}

/* Suppression dans l'ABR : gere les 3 cas vus en cours (feuille, 1 fils, 2 fils) */
ArbrePatient supprimer_patient(ArbrePatient arbre, int id, int *supprime) {
    if (supprime != NULL) {
        *supprime = 0; /* par defaut pas trouve */
    }
    if (arbre == NULL) {
        return NULL;
    }
    if (id < arbre->data.id) {
        arbre->gauche = supprimer_patient(arbre->gauche, id, supprime);
    } else if (id > arbre->data.id) {
        arbre->droite = supprimer_patient(arbre->droite, id, supprime);
    } else {
        if (supprime != NULL) {
            *supprime = 1;
        }
        /* Cas 1 et 2 : pas de fils ou un seul fils, on raccorde direct */
        if (arbre->gauche == NULL) {
            NoeudPatient *tmp = arbre->droite;
            free(arbre);
            return tmp;
        } else if (arbre->droite == NULL) {
            NoeudPatient *tmp = arbre->gauche;
            free(arbre);
            return tmp;
        }
        /* Cas 3 : 2 fils -> on remplace par le successeur (minimum a droite) puis on le supprime */
        NoeudPatient *succ = minimum_abr(arbre->droite);
        arbre->data = succ->data;
        arbre->droite = supprimer_patient(arbre->droite, succ->data.id, NULL);
    }
    return arbre;
}

/* Liberation en post-ordre (fils d'abord, parent ensuite pour pas perdre les pointeurs) */
void liberer_arbre_patients(ArbrePatient arbre) {
    if (arbre == NULL) {
        return;
    }
    liberer_arbre_patients(arbre->gauche);
    liberer_arbre_patients(arbre->droite);
    free(arbre);
}
