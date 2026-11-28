#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "soins_dossiers.h"
#include "patient_abr.h"
#include "file_priorite.h"
#include "modules_comp.h"

/* Ajout en tete de la liste simplement chainee des dossiers */
int ajouter_dossier(NoeudDossier **liste, Dossier d) {
    NoeudDossier *n = (NoeudDossier *)malloc(sizeof(NoeudDossier));
    if (n == NULL) {
        return 0;
    }
    n->data = d;
    n->suivant = *liste;
    *liste = n;
    return 1;
}

NoeudDossier *trouver_dossier(NoeudDossier *liste, int id_dossier) {
    NoeudDossier *cur = liste;
    while (cur != NULL) {
        if (cur->data.id_dossier == id_dossier) {
            return cur;
        }
        cur = cur->suivant;
    }
    return NULL;
}

int supprimer_dossier_par_id(NoeudDossier **liste, int id_dossier) {
    NoeudDossier *prec = NULL;
    NoeudDossier *cur = *liste;
    while (cur != NULL) {
        if (cur->data.id_dossier == id_dossier) {
            if (prec == NULL) {
                *liste = cur->suivant;
            } else {
                prec->suivant = cur->suivant;
            }
            free(cur);
            return 1;
        }
        prec = cur;
        cur = cur->suivant;
    }
    return 0;
}

int patient_est_en_soin(NoeudDossier *liste, int id_patient) {
    NoeudDossier *cur = liste;
    while (cur != NULL) {
        if (cur->data.id_patient == id_patient && cur->data.statut == STATUT_EN_COURS) {
            return 1;
        }
        cur = cur->suivant;
    }
    return 0;
}

/*
 * Appelle le prochain patient prioritaire, lui affecte un box compatible,
 * cree son dossier de soins et enregistre l'action dans la pile Undo.
 * Retourne : 1 = succes, 0 = file vide, -1 = aucun box compatible libre.
 */
int demarrer_prise_en_charge(SystemeUrgences *sys, int *id_dossier_out, int *id_box_out) {
    Admission prochain;
    if (!consulter_prochain_patient(sys->files, &prochain)) {
        return 0;
    }

    int idx_box = trouver_box_compatible(sys->boxes, MAX_BOXES, prochain.priorite);
    if (idx_box < 0) {
        return -1;
    }

    /* On defile maintenant qu'on est certain d'avoir un box libre */
    defiler_prochain_patient(sys->files, &prochain);

    Dossier d;
    memset(&d, 0, sizeof(Dossier));
    d.id_dossier = sys->prochain_id_dossier++;
    d.id_admission = prochain.id_admission;
    d.id_patient = prochain.id_patient;
    d.priorite = prochain.priorite;
    d.id_box = sys->boxes[idx_box].id_box;
    d.heure_arrivee = prochain.heure_arrivee;
    d.heure_debut_soin = time(NULL);
    d.heure_fin_soin = 0;
    strncpy(d.motif, prochain.motif, MAX_TEXTE - 1);
    strcpy(d.medecin, "En attente");
    strcpy(d.diagnostic, "Soin en cours...");
    d.statut = STATUT_EN_COURS;

    ajouter_dossier(&sys->dossiers, d);
    affecter_box(&sys->boxes[idx_box], d.id_dossier, d.id_patient);

    ActionUndo act;
    act.type = ACTION_PRISE_SOIN;
    act.admission = prochain;
    act.id_dossier = d.id_dossier;
    act.id_box = d.id_box;
    pile_push(&sys->pile_undo, act);

    if (id_dossier_out != NULL) *id_dossier_out = d.id_dossier;
    if (id_box_out != NULL) *id_box_out = d.id_box;
    return 1;
}

int terminer_prise_en_charge(SystemeUrgences *sys, int id_dossier, const char *medecin, const char *diagnostic) {
    NoeudDossier *n = trouver_dossier(sys->dossiers, id_dossier);
    if (n == NULL || n->data.statut != STATUT_EN_COURS) {
        return 0;
    }

    strncpy(n->data.medecin, (medecin && medecin[0]) ? medecin : "Dr. Garde", MAX_NOM - 1);
    n->data.medecin[MAX_NOM - 1] = '\0';
    strncpy(n->data.diagnostic, (diagnostic && diagnostic[0]) ? diagnostic : "RAS", MAX_TEXTE - 1);
    n->data.diagnostic[MAX_TEXTE - 1] = '\0';
    n->data.heure_fin_soin = time(NULL);
    n->data.statut = STATUT_TERMINE;

    liberer_box(sys->boxes, MAX_BOXES, n->data.id_box);
    return 1;
}

void liberer_dossiers(NoeudDossier **liste) {
    NoeudDossier *cur = *liste;
    while (cur != NULL) {
        NoeudDossier *suiv = cur->suivant;
        free(cur);
        cur = suiv;
    }
    *liste = NULL;
}

Statistiques calculer_statistiques(const SystemeUrgences *sys) {
    Statistiques st;
    memset(&st, 0, sizeof(Statistiques));

    st.total_patients = taille_arbre_patients(sys->patients);
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        st.en_attente_par_prio[i] = sys->files[i].taille;
        st.en_attente_total += sys->files[i].taille;
    }

    double somme_attente_sec = 0.0;
    int nb_attentes = 0;
    NoeudDossier *cur = sys->dossiers;
    while (cur != NULL) {
        if (cur->data.statut == STATUT_EN_COURS) {
            st.en_cours++;
        } else if (cur->data.statut == STATUT_TERMINE) {
            st.termines++;
        }
        if (cur->data.heure_debut_soin >= cur->data.heure_arrivee) {
            somme_attente_sec += difftime(cur->data.heure_debut_soin, cur->data.heure_arrivee);
            nb_attentes++;
        }
        cur = cur->suivant;
    }

    if (nb_attentes > 0) {
        st.temps_attente_moyen_min = (somme_attente_sec / 60.0) / (double)nb_attentes;
    }
    return st;
}
