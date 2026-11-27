#ifndef FILE_PRIORITE_H
#define FILE_PRIORITE_H

#include "models.h"

void init_files_urgence(FileUrgence files[NB_PRIORITES]);
int enfiler_admission(FileUrgence files[NB_PRIORITES], Admission adm);
int enfiler_en_tete(FileUrgence files[NB_PRIORITES], Admission adm);
int consulter_prochain_patient(const FileUrgence files[NB_PRIORITES], Admission *out);
int defiler_prochain_patient(FileUrgence files[NB_PRIORITES], Admission *out);

int patient_est_en_attente(const FileUrgence files[NB_PRIORITES], int id_patient);
int retirer_admission_par_id(FileUrgence files[NB_PRIORITES], int id_admission);
int compter_total_attente(const FileUrgence files[NB_PRIORITES]);
void liberer_files_urgence(FileUrgence files[NB_PRIORITES]);

#endif
