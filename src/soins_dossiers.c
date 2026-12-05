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

/* Ecriture en parcours prefixe (N-G-D) pour conserver la forme de l'ABR au rechargement */
static void ecrire_abr_prefixe(ArbrePatient arbre, FILE *f) {
    if (arbre == NULL) {
        return;
    }
    fwrite(&arbre->data, sizeof(Patient), 1, f);
    ecrire_abr_prefixe(arbre->gauche, f);
    ecrire_abr_prefixe(arbre->droite, f);
}

int sauvegarder_donnees_bin(const SystemeUrgences *sys, const char *chemin_patients, const char *chemin_dossiers) {
    FILE *fp = fopen(chemin_patients, "wb");
    if (fp == NULL) {
        return 0;
    }
    int nb_p = taille_arbre_patients(sys->patients);
    fwrite(&nb_p, sizeof(int), 1, fp);
    ecrire_abr_prefixe(sys->patients, fp);
    fclose(fp);

    FILE *fd = fopen(chemin_dossiers, "wb");
    if (fd == NULL) {
        return 0;
    }
    int nb_d = 0;
    NoeudDossier *cur = sys->dossiers;
    while (cur != NULL) {
        nb_d++;
        cur = cur->suivant;
    }
    fwrite(&nb_d, sizeof(int), 1, fd);
    cur = sys->dossiers;
    while (cur != NULL) {
        fwrite(&cur->data, sizeof(Dossier), 1, fd);
        cur = cur->suivant;
    }
    fclose(fd);
    return 1;
}

int charger_donnees_bin(SystemeUrgences *sys, const char *chemin_patients, const char *chemin_dossiers) {
    int charge = 0;

    FILE *fp = fopen(chemin_patients, "rb");
    if (fp != NULL) {
        int nb_p = 0, i;
        if (fread(&nb_p, sizeof(int), 1, fp) == 1) {
            for (i = 0; i < nb_p; i++) {
                Patient p;
                if (fread(&p, sizeof(Patient), 1, fp) == 1) {
                    sys->patients = inserer_patient(sys->patients, p);
                    if (p.id >= sys->prochain_id_patient) {
                        sys->prochain_id_patient = p.id + 1;
                    }
                }
            }
            charge = 1;
        }
        fclose(fp);
    }

    FILE *fd = fopen(chemin_dossiers, "rb");
    if (fd != NULL) {
        int nb_d = 0, i;
        if (fread(&nb_d, sizeof(int), 1, fd) == 1) {
            for (i = 0; i < nb_d; i++) {
                Dossier d;
                if (fread(&d, sizeof(Dossier), 1, fd) == 1) {
                    ajouter_dossier(&sys->dossiers, d);
                    if (d.id_dossier >= sys->prochain_id_dossier) {
                        sys->prochain_id_dossier = d.id_dossier + 1;
                    }
                    if (d.id_admission >= sys->prochain_id_admission) {
                        sys->prochain_id_admission = d.id_admission + 1;
                    }
                    /* Si un soin etait en cours, on re-marque le box comme occupe */
                    if (d.statut == STATUT_EN_COURS) {
                        int b;
                        for (b = 0; b < MAX_BOXES; b++) {
                            if (sys->boxes[b].id_box == d.id_box) {
                                affecter_box(&sys->boxes[b], d.id_dossier, d.id_patient);
                                break;
                            }
                        }
                    }
                }
            }
        }
        fclose(fd);
    }

    return charge;
}

int exporter_rapport_txt(const SystemeUrgences *sys, const char *chemin_rapport) {
    FILE *f = fopen(chemin_rapport, "w");
    if (f == NULL) {
        return 0;
    }

    Statistiques st = calculer_statistiques(sys);
    int niveau_alerte = 0;
    float sat = calculer_saturation(sys->files, sys->boxes, MAX_BOXES, &niveau_alerte);
    const char *etat = (niveau_alerte == 2) ? "CRITIQUE" : (niveau_alerte == 1 ? "TENDU" : "NORMAL");

    time_t now = time(NULL);
    fprintf(f, "========================================================\n");
    fprintf(f, "   RAPPORT D'ACTIVITE - SERVICE DES URGENCES (ENSI)\n");
    fprintf(f, "========================================================\n");
    fprintf(f, "Date de generation     : %s", ctime(&now));
    fprintf(f, "Etat du service        : %s (Saturation : %.1f%%)\n\n", etat, sat);

    fprintf(f, "--- INDICATEURS CLES ---\n");
    fprintf(f, "Patients enregistres   : %d\n", st.total_patients);
    fprintf(f, "Patients en attente    : %d (P1:%d | P2:%d | P3:%d | P4:%d)\n",
            st.en_attente_total,
            st.en_attente_par_prio[0], st.en_attente_par_prio[1],
            st.en_attente_par_prio[2], st.en_attente_par_prio[3]);
    fprintf(f, "Soins en cours         : %d / %d box occupes\n",
            st.en_cours, compter_boxes_occupes(sys->boxes, MAX_BOXES));
    fprintf(f, "Dossiers termines      : %d\n", st.termines);
    fprintf(f, "Temps d'attente moyen  : %.1f min\n\n", st.temps_attente_moyen_min);

    fprintf(f, "--- HISTORIQUE DES DOSSIERS ---\n");
    NoeudDossier *cur = sys->dossiers;
    if (cur == NULL) {
        fprintf(f, "(Aucun dossier enregistre)\n");
    }
    while (cur != NULL) {
        NoeudPatient *np = rechercher_patient(sys->patients, cur->data.id_patient);
        const char *nom = np ? np->data.nom : "Inconnu";
        const char *prenom = np ? np->data.prenom : "";
        fprintf(f, "#%d | Patient: %s %s (ID:%d) | %s | Box %d | %s | Dr: %s | Diag: %s\n",
                cur->data.id_dossier, nom, prenom, cur->data.id_patient,
                priorite_label(cur->data.priorite), cur->data.id_box,
                cur->data.statut == STATUT_TERMINE ? "TERMINE" : "EN COURS",
                cur->data.medecin, cur->data.diagnostic);
        cur = cur->suivant;
    }

    fclose(f);
    return 1;
}

/* Jeu de donnees initial pratique pour la demonstration au premier lancement */
void charger_donnees_demo(SystemeUrgences *sys) {
    Patient exemples[4] = {
        {1, "Ben Ali",   "Youssef", 64, "22145890", "O+", "Hypertension"},
        {2, "Trabelsi",  "Amira",   29, "55892104", "A+", "Asthme leger"},
        {3, "Gharbi",    "Karim",   41, "98331209", "B-", "Aucun"},
        {4, "Mansouri",  "Nour",    19, "29774512", "AB+", "Allergie penicilline"}
    };
    int i;
    for (i = 0; i < 4; i++) {
        sys->patients = inserer_patient(sys->patients, exemples[i]);
    }
    sys->prochain_id_patient = 5;

    time_t now = time(NULL);
    Admission adms[3] = {
        {1, 1, "Douleur thoracique aigue", PRIO_CRITIQUE, now - 120, STATUT_EN_ATTENTE, 0},
        {2, 2, "Crise d'asthme moderee",   PRIO_URGENT,   now - 300, STATUT_EN_ATTENTE, 0},
        {3, 4, "Entorse cheville droite",  PRIO_MINEUR,   now - 60,  STATUT_EN_ATTENTE, 0}
    };
    for (i = 0; i < 3; i++) {
        enfiler_admission(sys->files, adms[i]);
    }
    sys->prochain_id_admission = 4;
}
