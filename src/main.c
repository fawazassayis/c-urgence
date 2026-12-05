#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define CREER_DOSSIER(d) _mkdir(d)
#else
#include <sys/stat.h>
#define CREER_DOSSIER(d) mkdir((d), 0755)
#endif
#include "models.h"
#include "patient_abr.h"
#include "file_priorite.h"
#include "soins_dossiers.h"
#include "modules_comp.h"
#include "ui_gtk.h"

#define FICHIER_PATIENTS "data/patients.dat"
#define FICHIER_DOSSIERS "data/dossiers.dat"

/* Initialise tous les pointeurs, compteurs et structures au demarrage */
static void init_systeme(SystemeUrgences *sys) {
    memset(sys, 0, sizeof(SystemeUrgences));
    sys->prochain_id_patient = 1;
    sys->prochain_id_admission = 1;
    sys->prochain_id_dossier = 1;

    init_files_urgence(sys->files);
    init_boxes(sys->boxes);
    pile_init(&sys->pile_undo);
}

/* On passe dans chaque module pour liberer tous les malloc avant de quitter */
static void liberer_systeme(SystemeUrgences *sys) {
    liberer_arbre_patients(sys->patients);
    liberer_files_urgence(sys->files);
    liberer_dossiers(&sys->dossiers);
    pile_liberer(&sys->pile_undo);
}

int main(int argc, char **argv) {
    SystemeUrgences sys;
    init_systeme(&sys);

    /* On cree le dossier data/ s'il n'existe pas encore (sans raler s'il est deja la) */
    CREER_DOSSIER("data");

    /* Si c'est le tout premier lancement (pas de fichiers .dat), on charge le jeu de demo */
    if (!charger_donnees_bin(&sys, FICHIER_PATIENTS, FICHIER_DOSSIERS)) {
        charger_donnees_demo(&sys);
    }

    int status = lancer_interface_gtk(&sys, argc, argv);

    /* Des que l'utilisateur ferme la fenetre, on sauvegarde tout et on nettoie la memoire */
    sauvegarder_donnees_bin(&sys, FICHIER_PATIENTS, FICHIER_DOSSIERS);
    liberer_systeme(&sys);
    return status;
}
