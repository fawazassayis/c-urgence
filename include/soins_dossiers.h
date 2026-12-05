#ifndef SOINS_DOSSIERS_H
#define SOINS_DOSSIERS_H

#include "models.h"

/* Operations de base sur la liste chainee des dossiers */
int ajouter_dossier(NoeudDossier **liste, Dossier d);
NoeudDossier *trouver_dossier(NoeudDossier *liste, int id_dossier);
int supprimer_dossier_par_id(NoeudDossier **liste, int id_dossier);
int patient_est_en_soin(NoeudDossier *liste, int id_patient);

/* Cycle complet d'une prise en charge (appel -> soins -> cloture) */
int consulter_prochain_dispatchable(const SystemeUrgences *sys, Admission *adm_out, int *idx_box_out);
int demarrer_prise_en_charge(SystemeUrgences *sys, int *id_dossier_out, int *id_box_out);
int terminer_prise_en_charge(SystemeUrgences *sys, int id_dossier, const char *medecin,
                             const char *diagnostic, const char *prescription,
                             OrientationSortie orientation);
void liberer_dossiers(NoeudDossier **liste);

/* Stats, sauvegarde binaire, export rapport et jeu de demo */
Statistiques calculer_statistiques(const SystemeUrgences *sys);

int sauvegarder_donnees_bin(const SystemeUrgences *sys, const char *chemin_patients, const char *chemin_dossiers);
int charger_donnees_bin(SystemeUrgences *sys, const char *chemin_patients, const char *chemin_dossiers);
int exporter_rapport_txt(const SystemeUrgences *sys, const char *chemin_rapport);
void charger_donnees_demo(SystemeUrgences *sys);

#endif
