#ifndef PATIENT_ABR_H
#define PATIENT_ABR_H

#include "models.h"

/* Fonction passee en parametre au parcours infixe (ex: pour remplir le tableau GTK) */
typedef void (*PatientCallback)(const Patient *p, void *user_data);

NoeudPatient *creer_noeud_patient(Patient p);
ArbrePatient inserer_patient(ArbrePatient arbre, Patient p);
NoeudPatient *rechercher_patient(ArbrePatient arbre, int id);
int modifier_patient(ArbrePatient arbre, Patient p);
ArbrePatient supprimer_patient(ArbrePatient arbre, int id, int *supprime);

void parcours_infixe_patients(ArbrePatient arbre, PatientCallback cb, void *user_data);
int taille_arbre_patients(ArbrePatient arbre);
void liberer_arbre_patients(ArbrePatient arbre);

#endif
