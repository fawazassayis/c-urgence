#ifndef FILE_PRIORITE_H
#define FILE_PRIORITE_H

#include "models.h"

/* Gestion des 4 files d'attente (une par niveau de priorite P1 -> P4) */
void init_files_urgence(FileUrgence files[NB_PRIORITES]);
int enfiler_admission(FileUrgence files[NB_PRIORITES], Admission adm);
int enfiler_en_tete(FileUrgence files[NB_PRIORITES], Admission adm);
int consulter_prochain_patient(const FileUrgence files[NB_PRIORITES], Admission *out);
int defiler_prochain_patient(FileUrgence files[NB_PRIORITES], Admission *out);
int defiler_priorite(FileUrgence files[NB_PRIORITES], Priorite p, Admission *out);

/* Utilitaires de verification, retrait et remontee de priorite */
int patient_est_en_attente(const FileUrgence files[NB_PRIORITES], int id_patient);
int retirer_admission_par_id(FileUrgence files[NB_PRIORITES], int id_admission);
void promouvoir_noeud_file(FileUrgence files[NB_PRIORITES], int idx, NoeudFile *prec, NoeudFile *cur, time_t maintenant);
int escalader_admission_par_id(FileUrgence files[NB_PRIORITES], int id_admission, time_t maintenant);
int compter_total_attente(const FileUrgence files[NB_PRIORITES]);
void liberer_files_urgence(FileUrgence files[NB_PRIORITES]);

#endif
