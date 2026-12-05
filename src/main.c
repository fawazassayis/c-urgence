#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "models.h"
#include "patient_abr.h"
#include "file_priorite.h"
#include "soins_dossiers.h"
#include "modules_comp.h"
#include "ui_gtk.h"

#define FICHIER_PATIENTS "data/patients.dat"
#define FICHIER_DOSSIERS "data/dossiers.dat"

static void init_systeme(SystemeUrgences *sys) {
    memset(sys, 0, sizeof(SystemeUrgences));
    sys->patients = NULL;
    sys->dossiers = NULL;
    sys->prochain_id_patient = 1;
    sys->prochain_id_admission = 1;
    sys->prochain_id_dossier = 1;
    sys->mode_demo_escalade = 0;

    init_files_urgence(sys->files);
    init_boxes(sys->boxes);
    pile_init(&sys->pile_undo);
}

static void liberer_systeme(SystemeUrgences *sys) {
    liberer_arbre_patients(sys->patients);
    liberer_files_urgence(sys->files);
    liberer_dossiers(&sys->dossiers);
    pile_liberer(&sys->pile_undo);
}

int main(int argc, char **argv) {
    SystemeUrgences sys;
    init_systeme(&sys);

    /* Creation du dossier data/ s'il n'existe pas encore */
    mkdir("data", 0755);

    /* Chargement des fichiers binaires, sinon chargement du jeu de demonstration */
    if (!charger_donnees_bin(&sys, FICHIER_PATIENTS, FICHIER_DOSSIERS)) {
        charger_donnees_demo(&sys);
    }

    int status = lancer_interface_gtk(&sys, argc, argv);

    /* Sauvegarde automatique et liberation propre de toute la memoire dynamique */
    sauvegarder_donnees_bin(&sys, FICHIER_PATIENTS, FICHIER_DOSSIERS);
    liberer_systeme(&sys);
    return status;
}
