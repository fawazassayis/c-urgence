#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <sys/stat.h>
#include "models.h"
#include "patient_abr.h"
#include "file_priorite.h"
#include "soins_dossiers.h"
#include "modules_comp.h"

static void compter_cb(const Patient *p, void *ud) {
    (void)p;
    int *c = (int *)ud;
    (*c)++;
}

int main(void) {
    SystemeUrgences sys;
    memset(&sys, 0, sizeof(sys));
    sys.prochain_id_patient = 1;
    sys.prochain_id_admission = 1;
    sys.prochain_id_dossier = 1;
    init_files_urgence(sys.files);
    init_boxes(sys.boxes);
    pile_init(&sys.pile_undo);

    /* 1. Test ABR : insertion, recherche, parcours infixe, suppression (3 cas) */
    charger_donnees_demo(&sys);
    assert(taille_arbre_patients(sys.patients) == 4);
    assert(rechercher_patient(sys.patients, 2) != NULL);

    int visited = 0;
    parcours_infixe_patients(sys.patients, compter_cb, &visited);
    assert(visited == 4);

    int sup = 0;
    sys.patients = supprimer_patient(sys.patients, 3, &sup);
    assert(sup == 1 && taille_arbre_patients(sys.patients) == 3);

    /* 2. Test Module Comp 1 : Escalade anti-famine + Saturation */
    time_t futur = time(NULL) + 120;
    int esc = verifier_et_escalader(sys.files, futur, 1);
    assert(esc >= 2); /* P2->P1 et P4->P3 */

    int alerte = 0;
    float sat = calculer_saturation(sys.files, sys.boxes, MAX_BOXES, &alerte);
    assert(sat >= 0.0f && sat <= 100.0f);

    /* 3. Test Module Comp 2 : Affectation box compatible + Pile LIFO Undo */
    int id_d = 0, id_b = 0;
    int r = demarrer_prise_en_charge(&sys, &id_d, &id_b);
    assert(r == 1 && id_b == 1); /* P1 -> Box 1 Reanimation */
    assert(compter_boxes_occupes(sys.boxes, MAX_BOXES) == 1);

    char msg[128];
    assert(annuler_derniere_action(&sys, msg, sizeof(msg)) == 1);
    assert(compter_boxes_occupes(sys.boxes, MAX_BOXES) == 0);

    /* Re-prise en charge et cloture */
    assert(demarrer_prise_en_charge(&sys, &id_d, &id_b) == 1);
    assert(terminer_prise_en_charge(&sys, id_d, "Dr. Test", "Stabilise") == 1);
    assert(compter_boxes_occupes(sys.boxes, MAX_BOXES) == 0);

    /* 4. Test Fichiers binaires + Rapport texte */
    mkdir("data", 0755);
    assert(sauvegarder_donnees_bin(&sys, "data/test_p.dat", "data/test_d.dat") == 1);
    assert(exporter_rapport_txt(&sys, "data/test_rapport.txt") == 1);

    SystemeUrgences sys2;
    memset(&sys2, 0, sizeof(sys2));
    init_files_urgence(sys2.files);
    init_boxes(sys2.boxes);
    pile_init(&sys2.pile_undo);
    assert(charger_donnees_bin(&sys2, "data/test_p.dat", "data/test_d.dat") == 1);
    assert(taille_arbre_patients(sys2.patients) == 3);

    liberer_arbre_patients(sys.patients);
    liberer_files_urgence(sys.files);
    liberer_dossiers(&sys.dossiers);
    pile_liberer(&sys.pile_undo);

    liberer_arbre_patients(sys2.patients);
    liberer_files_urgence(sys2.files);
    liberer_dossiers(&sys2.dossiers);
    pile_liberer(&sys2.pile_undo);

    printf("TOUS LES TESTS BACKEND ONT REUSSI !\n");
    return 0;
}
