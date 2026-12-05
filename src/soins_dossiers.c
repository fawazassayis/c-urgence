#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "soins_dossiers.h"
#include "patient_abr.h"
#include "file_priorite.h"
#include "modules_comp.h"

/* Ajoute un nouveau dossier en tete de liste pour garder les plus recents en premier (O(1)) */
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

/* Parcourt la liste chainee pour retrouver un dossier a partir de son numero */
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

/* Supprime un dossier precis de la liste (utilise si on fait Undo sur une mise en soin) */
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

/* Verifie si le patient est actuellement installe dans un box (soin non cloture) */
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
 * Cherche le patient le plus urgent qui a au moins un box compatible libre.
 * Ca sert aussi pour l'apercu sur le tableau de bord et ca evite de bloquer
 * tout le monde si la rea est pleine alors que la consultation est vide.
 * Renvoie : 1 = trouve, 0 = file vide, -1 = des gens attendent mais aucun box compatible.
 */
int consulter_prochain_dispatchable(const SystemeUrgences *sys, Admission *adm_out, int *idx_box_out) {
    if (compter_total_attente(sys->files) == 0) {
        return 0;
    }

    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        if (sys->files[i].tete != NULL) {
            int b = trouver_box_compatible(sys->boxes, MAX_BOXES, sys->files[i].tete->data.priorite);
            if (b >= 0) {
                if (adm_out != NULL) *adm_out = sys->files[i].tete->data;
                if (idx_box_out != NULL) *idx_box_out = b;
                return 1;
            }
        }
    }
    return -1;
}

/*
 * Fait rentrer le prochain patient eligible dans son box, ouvre son dossier medical
 * et empile l'operation dans la pile Undo au cas ou on se serait trompe.
 */
int demarrer_prise_en_charge(SystemeUrgences *sys, int *id_dossier_out, int *id_box_out) {
    Admission cible;
    int idx_box = -1;
    int res = consulter_prochain_dispatchable(sys, &cible, &idx_box);
    if (res <= 0) {
        return res;
    }

    Admission prochain;
    if (!defiler_priorite(sys->files, cible.priorite, &prochain)) {
        return 0;
    }

    Dossier d;
    memset(&d, 0, sizeof(Dossier));
    d.id_dossier = sys->prochain_id_dossier;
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
    strcpy(d.prescription, "-");
    d.orientation = 0;
    d.statut = STATUT_EN_COURS;

    if (!ajouter_dossier(&sys->dossiers, d)) {
        /* En cas de souci d'allocation, on remet le patient devant sa file pour ne pas le perdre */
        enfiler_en_tete(sys->files, prochain);
        return -1;
    }
    sys->prochain_id_dossier++;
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

/* Cloture un soin en cours avec medecin, diagnostic, prescription et mode de sortie, puis libere le box */
int terminer_prise_en_charge(SystemeUrgences *sys, int id_dossier, const char *medecin,
                             const char *diagnostic, const char *prescription,
                             OrientationSortie orientation) {
    NoeudDossier *n = trouver_dossier(sys->dossiers, id_dossier);
    if (n == NULL || n->data.statut != STATUT_EN_COURS) {
        return 0;
    }

    strncpy(n->data.medecin, (medecin && medecin[0]) ? medecin : "Dr. Garde", MAX_NOM - 1);
    n->data.medecin[MAX_NOM - 1] = '\0';
    strncpy(n->data.diagnostic, (diagnostic && diagnostic[0]) ? diagnostic : "RAS", MAX_TEXTE - 1);
    n->data.diagnostic[MAX_TEXTE - 1] = '\0';
    strncpy(n->data.prescription, (prescription && prescription[0]) ? prescription : "Aucune", MAX_TEXTE - 1);
    n->data.prescription[MAX_TEXTE - 1] = '\0';

    if ((int)orientation < SORTIE_DOMICILE || (int)orientation > NB_ORIENTATIONS) {
        orientation = SORTIE_DOMICILE;
    }
    n->data.orientation = orientation;
    n->data.heure_fin_soin = time(NULL);
    n->data.statut = STATUT_TERMINE;

    liberer_box(sys->boxes, MAX_BOXES, n->data.id_box);
    return 1;
}

/* Libere toute la liste chainee des dossiers */
void liberer_dossiers(NoeudDossier **liste) {
    NoeudDossier *cur = *liste;
    while (cur != NULL) {
        NoeudDossier *suiv = cur->suivant;
        free(cur);
        cur = suiv;
    }
    *liste = NULL;
}

/* Calcule les chiffres cles affiches sur le tableau de bord et dans le rapport texte */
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
            int o_idx = (int)cur->data.orientation - 1;
            if (o_idx >= 0 && o_idx < NB_ORIENTATIONS) {
                st.sorties_par_type[o_idx]++;
            }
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

#define MAGIC_FILE_ATTENTE 0x55524751u /* "URGQ" pour reperer la section file d'attente dans dossiers.dat */

/* On ecrit l'ABR en parcours prefixe (Noeud-Gauche-Droite) comme ca au rechargement l'arbre garde exactement la meme forme */
static int ecrire_abr_prefixe(ArbrePatient arbre, FILE *f) {
    if (arbre == NULL) {
        return 1;
    }
    if (fwrite(&arbre->data, sizeof(Patient), 1, f) != 1) {
        return 0;
    }
    return ecrire_abr_prefixe(arbre->gauche, f) && ecrire_abr_prefixe(arbre->droite, f);
}

/* Insertion en fin de liste pour garder l'ordre exact quand on recharge dossiers.dat */
static int ajouter_dossier_queue(NoeudDossier **tete, NoeudDossier **queue, Dossier d) {
    NoeudDossier *n = (NoeudDossier *)malloc(sizeof(NoeudDossier));
    if (n == NULL) {
        return 0;
    }
    n->data = d;
    n->suivant = NULL;
    if (*queue != NULL) {
        (*queue)->suivant = n;
    } else {
        *tete = n;
    }
    *queue = n;
    return 1;
}

/* Sauvegarde l'ABR des patients, la liste des dossiers et les files d'attente en binaire */
int sauvegarder_donnees_bin(const SystemeUrgences *sys, const char *chemin_patients, const char *chemin_dossiers) {
    FILE *fp = fopen(chemin_patients, "wb");
    if (fp == NULL) {
        return 0;
    }
    int nb_p = taille_arbre_patients(sys->patients);
    int ok_p = (fwrite(&nb_p, sizeof(int), 1, fp) == 1) && ecrire_abr_prefixe(sys->patients, fp);
    if (fclose(fp) != 0 || !ok_p) {
        return 0;
    }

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
    int ok_d = (fwrite(&nb_d, sizeof(int), 1, fd) == 1);
    cur = sys->dossiers;
    while (ok_d && cur != NULL) {
        if (fwrite(&cur->data, sizeof(Dossier), 1, fd) != 1) {
            ok_d = 0;
        }
        cur = cur->suivant;
    }

    /* On enchaine directement la sauvegarde des 4 files d'attente (P1 -> P4) a la fin du fichier */
    if (ok_d) {
        unsigned int magic = MAGIC_FILE_ATTENTE;
        int nb_a = compter_total_attente(sys->files);
        ok_d = (fwrite(&magic, sizeof(magic), 1, fd) == 1) &&
               (fwrite(&nb_a, sizeof(int), 1, fd) == 1);
        int i;
        for (i = 0; ok_d && i < NB_PRIORITES; i++) {
            NoeudFile *nf = sys->files[i].tete;
            while (ok_d && nf != NULL) {
                if (fwrite(&nf->data, sizeof(Admission), 1, fd) != 1) {
                    ok_d = 0;
                }
                nf = nf->suivant;
            }
        }
    }

    if (fclose(fd) != 0 || !ok_d) {
        return 0;
    }
    return 1;
}

/* Recharge les fichiers .dat au lancement ; renvoie 1 si au moins un fichier a ete lu */
int charger_donnees_bin(SystemeUrgences *sys, const char *chemin_patients, const char *chemin_dossiers) {
    int charge = 0;

    FILE *fp = fopen(chemin_patients, "rb");
    if (fp != NULL) {
        int nb_p = 0, i;
        if (fread(&nb_p, sizeof(int), 1, fp) == 1 && nb_p >= 0) {
            for (i = 0; i < nb_p; i++) {
                Patient p;
                if (fread(&p, sizeof(Patient), 1, fp) != 1) {
                    break;
                }
                sys->patients = inserer_patient(sys->patients, p);
                if (p.id >= sys->prochain_id_patient) {
                    sys->prochain_id_patient = p.id + 1;
                }
            }
            charge = 1;
        }
        fclose(fp);
    }

    FILE *fd = fopen(chemin_dossiers, "rb");
    if (fd != NULL) {
        int nb_d = 0, i;
        NoeudDossier *queue_dossiers = sys->dossiers;
        while (queue_dossiers != NULL && queue_dossiers->suivant != NULL) {
            queue_dossiers = queue_dossiers->suivant;
        }
        if (fread(&nb_d, sizeof(int), 1, fd) == 1 && nb_d >= 0) {
            int lecture_complete = 1;
            for (i = 0; i < nb_d; i++) {
                Dossier d;
                if (fread(&d, sizeof(Dossier), 1, fd) != 1) {
                    lecture_complete = 0;
                    break;
                }
                ajouter_dossier_queue(&sys->dossiers, &queue_dossiers, d);
                if (d.id_dossier >= sys->prochain_id_dossier) {
                    sys->prochain_id_dossier = d.id_dossier + 1;
                }
                if (d.id_admission >= sys->prochain_id_admission) {
                    sys->prochain_id_admission = d.id_admission + 1;
                }
                /* On remonte aussi prochain_id_patient a partir des dossiers pour ne pas reattribuer l'id d'un patient supprime */
                if (d.id_patient >= sys->prochain_id_patient) {
                    sys->prochain_id_patient = d.id_patient + 1;
                }
                /* Si un soin n'etait pas fini a la fermeture, on rebloque son box */
                if (d.statut == STATUT_EN_COURS) {
                    int b;
                    for (b = 0; b < MAX_BOXES; b++) {
                        if (sys->boxes[b].id_box == d.id_box && !sys->boxes[b].occupe) {
                            affecter_box(&sys->boxes[b], d.id_dossier, d.id_patient);
                            break;
                        }
                    }
                }
            }

            /* Si la marque URGQ est la, on recharge aussi les patients qui attendaient en file */
            unsigned int magic = 0;
            int nb_a = 0;
            if (lecture_complete &&
                fread(&magic, sizeof(magic), 1, fd) == 1 &&
                magic == MAGIC_FILE_ATTENTE &&
                fread(&nb_a, sizeof(int), 1, fd) == 1 &&
                nb_a >= 0) {
                for (i = 0; i < nb_a; i++) {
                    Admission adm;
                    if (fread(&adm, sizeof(Admission), 1, fd) != 1) {
                        break;
                    }
                    enfiler_admission(sys->files, adm);
                    if (adm.id_admission >= sys->prochain_id_admission) {
                        sys->prochain_id_admission = adm.id_admission + 1;
                    }
                    if (adm.id_patient >= sys->prochain_id_patient) {
                        sys->prochain_id_patient = adm.id_patient + 1;
                    }
                }
            }
            charge = 1;
        }
        fclose(fd);
    }

    return charge;
}

/* Genere un rapport texte lisible pour l'equipe medicale (ou a imprimer) */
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
    const char *date_str = ctime(&now);
    fprintf(f, "========================================================\n");
    fprintf(f, "   RAPPORT D'ACTIVITE - SERVICE DES URGENCES (ENSI)\n");
    fprintf(f, "========================================================\n");
    fprintf(f, "Date de generation     : %s", date_str ? date_str : "Inconnue\n");
    fprintf(f, "Etat du service        : %s (Saturation : %.1f%%)\n\n", etat, sat);

    fprintf(f, "--- INDICATEURS CLES ---\n");
    fprintf(f, "Patients enregistres   : %d\n", st.total_patients);
    fprintf(f, "Patients en attente    : %d (P1:%d | P2:%d | P3:%d | P4:%d)\n",
            st.en_attente_total,
            st.en_attente_par_prio[0], st.en_attente_par_prio[1],
            st.en_attente_par_prio[2], st.en_attente_par_prio[3]);
    fprintf(f, "Soins en cours         : %d / %d box occupes\n",
            st.en_cours, compter_boxes_occupes(sys->boxes, MAX_BOXES));
    fprintf(f, "Dossiers termines      : %d (Domicile:%d | Hosp:%d | Transfert:%d | Obs:%d)\n",
            st.termines,
            st.sorties_par_type[0], st.sorties_par_type[1],
            st.sorties_par_type[2], st.sorties_par_type[3]);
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
        fprintf(f, "#%d | Patient: %s %s (ID:%d) | %s | Box %d | %s | Sortie: %s | Dr: %s | Diag: %s | Presc: %s\n",
                cur->data.id_dossier, nom, prenom, cur->data.id_patient,
                priorite_label(cur->data.priorite), cur->data.id_box,
                cur->data.statut == STATUT_TERMINE ? "TERMINE" : "EN COURS",
                orientation_label(cur->data.orientation),
                cur->data.medecin, cur->data.diagnostic, cur->data.prescription);
        cur = cur->suivant;
    }

    fclose(f);
    return 1;
}

/* Quelques patients et admissions d'exemple pour ne pas demarrer sur un ecran vide en soutenance */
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
        {1, 1, "Douleur thoracique aigue", PRIO_CRITIQUE, now - 120, now - 120, STATUT_EN_ATTENTE, 0},
        {2, 2, "Crise d'asthme moderee",   PRIO_URGENT,   now - 300, now - 300, STATUT_EN_ATTENTE, 0},
        {3, 4, "Entorse cheville droite",  PRIO_MINEUR,   now - 60,  now - 60,  STATUT_EN_ATTENTE, 0}
    };
    for (i = 0; i < 3; i++) {
        enfiler_admission(sys->files, adms[i]);
    }
    sys->prochain_id_admission = 4;
}
