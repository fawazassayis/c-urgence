#include <stdio.h>
#include <assert.h>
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

/* Petit callback qui compte combien de noeuds on visite pendant le parcours infixe */
static void compter_cb(const Patient *p, void *ud) {
    (void)p;
    int *c = (int *)ud;
    (*c)++;
}

/* Pour tout nettoyer proprement entre deux scenarios de test */
static void lib_sys(SystemeUrgences *sys) {
    liberer_arbre_patients(sys->patients);
    liberer_files_urgence(sys->files);
    liberer_dossiers(&sys->dossiers);
    pile_liberer(&sys->pile_undo);
}

static void init_sys_test(SystemeUrgences *sys) {
    memset(sys, 0, sizeof(*sys));
    sys->prochain_id_patient = 1;
    sys->prochain_id_admission = 1;
    sys->prochain_id_dossier = 1;
    init_files_urgence(sys->files);
    init_boxes(sys->boxes);
    pile_init(&sys->pile_undo);
}

int main(void) {
    SystemeUrgences sys;
    init_sys_test(&sys);

    /* 1. Verification de l'ABR : ajout, parcours trie, modif et suppression des 3 cas */
    Patient p10 = {10, "Ten", "A", 30, "111", "O+", "Aucun"};
    Patient p5  = {5,  "Five", "B", 25, "222", "A+", "Aucun"};
    Patient p15 = {15, "Fifteen", "C", 40, "333", "B+", "Aucun"};
    Patient p12 = {12, "Twelve", "D", 50, "444", "AB+", "Aucun"};
    Patient p20 = {20, "Twenty", "E", 60, "555", "O-", "Aucun"};
    sys.patients = inserer_patient(sys.patients, p10);
    sys.patients = inserer_patient(sys.patients, p5);
    sys.patients = inserer_patient(sys.patients, p15);
    sys.patients = inserer_patient(sys.patients, p12);
    sys.patients = inserer_patient(sys.patients, p20);
    assert(taille_arbre_patients(sys.patients) == 5);

    int visited = 0;
    parcours_infixe_patients(sys.patients, compter_cb, &visited);
    assert(visited == 5);

    p12.age = 51;
    assert(modifier_patient(sys.patients, p12) == 1);
    assert(rechercher_patient(sys.patients, 12)->data.age == 51);

    /* Suppression feuille (5), 2 fils (10 racine), 1 fils (15 apres suppression de 20), inexistant */
    int sup = 0;
    sys.patients = supprimer_patient(sys.patients, 5, &sup);  /* feuille */
    assert(sup == 1 && taille_arbre_patients(sys.patients) == 4);
    sup = 0;
    sys.patients = supprimer_patient(sys.patients, 10, &sup); /* racine a 2 fils */
    assert(sup == 1 && taille_arbre_patients(sys.patients) == 3);
    sup = 0;
    sys.patients = supprimer_patient(sys.patients, 20, &sup); /* feuille droite de 15 */
    assert(sup == 1 && taille_arbre_patients(sys.patients) == 2);
    sup = 0;
    sys.patients = supprimer_patient(sys.patients, 15, &sup); /* noeud a 1 fils gauche (12) */
    assert(sup == 1 && taille_arbre_patients(sys.patients) == 1);
    assert(rechercher_patient(sys.patients, 12) != NULL);
    sup = 0;
    sys.patients = supprimer_patient(sys.patients, 999, &sup); /* inexistant */
    assert(sup == 0 && taille_arbre_patients(sys.patients) == 1);
    lib_sys(&sys);

    /* 2. Test de l'escalade anti-famine : on verifie que heure_arrivee ne bouge pas et que chaque niveau a son chrono */
    init_sys_test(&sys);
    time_t base = 1700000000;
    Patient pat = {1, "Test", "Esc", 35, "000", "O+", ""};
    sys.patients = inserer_patient(sys.patients, pat);
    Admission adm_p4 = {1, 1, "Entorse", PRIO_MINEUR, base, base, STATUT_EN_ATTENTE, 0};
    assert(enfiler_admission(sys.files, adm_p4) == 1);

    /* Apres 25s en mode demo (>= 20s), P4 passe en P3 mais garde heure_arrivee == base */
    assert(verifier_et_escalader(sys.files, base + 25, 1) == 1);
    Admission peek;
    assert(consulter_prochain_patient(sys.files, &peek) == 1);
    assert(peek.priorite == PRIO_MODERE && peek.escalade == 1);
    assert(peek.heure_arrivee == base);

    /* 10s plus tard (total 35s, seulement 10s en P3 < 15s) : ne doit PAS encore escalader */
    assert(verifier_et_escalader(sys.files, base + 35, 1) == 0);
    /* 16s apres la premiere escalade (base + 41s) : P3 passe en P2 */
    assert(verifier_et_escalader(sys.files, base + 41, 1) == 1);
    assert(consulter_prochain_patient(sys.files, &peek) == 1);
    assert(peek.priorite == PRIO_URGENT && peek.heure_arrivee == base);
    lib_sys(&sys);

    /* 3. Test anti-blocage : si la rea est pleine, un P3 doit quand meme passer en consultation + test Undo */
    init_sys_test(&sys);
    int i;
    for (i = 1; i <= 4; i++) {
        Patient p = {i, "Nom", "Prenom", 30, "123", "O+", ""};
        sys.patients = inserer_patient(sys.patients, p);
    }
    sys.prochain_id_patient = 5;
    /* 3 patients P1 + 1 patient P3 */
    for (i = 1; i <= 3; i++) {
        Admission a = {i, i, "Critique", PRIO_CRITIQUE, base, base, STATUT_EN_ATTENTE, 0};
        enfiler_admission(sys.files, a);
    }
    Admission a_p3 = {4, 4, "Fievre", PRIO_MODERE, base, base, STATUT_EN_ATTENTE, 0};
    enfiler_admission(sys.files, a_p3);
    sys.prochain_id_admission = 5;

    int id_d = 0, id_b = 0;
    assert(demarrer_prise_en_charge(&sys, &id_d, &id_b) == 1 && id_b == 1); /* P1 -> Box 1 Rea */
    assert(demarrer_prise_en_charge(&sys, &id_d, &id_b) == 1 && id_b == 2); /* P1 -> Box 2 Rea */
    /* Les 2 box Rea sont pleins, le 3e P1 attend, mais P3 DOIT pouvoir aller en Consultation (Box 5) */
    assert(demarrer_prise_en_charge(&sys, &id_d, &id_b) == 1 && id_b == 5);

    /* Test Undo ACTION_PRISE_SOIN puis ACTION_ADMISSION */
    char msg[128];
    assert(annuler_derniere_action(&sys, msg, sizeof(msg)) == 1);
    assert(sys.boxes[4].occupe == 0);
    assert(patient_est_en_attente(sys.files, 4) == 1);

    Admission a_undo = {5, 4, "Douleur", PRIO_MINEUR, base, base, STATUT_EN_ATTENTE, 0};
    enfiler_admission(sys.files, a_undo);
    ActionUndo act_adm = {ACTION_ADMISSION, a_undo, -1, -1};
    pile_push(&sys.pile_undo, act_adm);
    assert(annuler_derniere_action(&sys, msg, sizeof(msg)) == 1);
    assert(compter_total_attente(sys.files) == 2); /* il reste le 3e P1 et le P3 */

    /* Cloture d'un soin en cours avec orientation + prescription et verification stats */
    assert(terminer_prise_en_charge(&sys, 1, "Dr. Test", "Stabilise", "Paracetamol 1g + Repos", SORTIE_DOMICILE) == 1);
    assert(compter_boxes_occupes(sys.boxes, MAX_BOXES) == 1);
    NoeudDossier *d1 = trouver_dossier(sys.dossiers, 1);
    assert(d1 != NULL && d1->data.orientation == SORTIE_DOMICILE);
    assert(strcmp(d1->data.prescription, "Paracetamol 1g + Repos") == 0);
    assert(strcmp(orientation_label(d1->data.orientation), "Retour a domicile") == 0);

    /* 4. Test sauvegarde/chargement binaire : files conservees, meme ordre des dossiers et pas de conflit d'ID */
    assert(demarrer_prise_en_charge(&sys, &id_d, &id_b) == 1); /* prend patient 3 (P1) -> Box 1 */
    assert(demarrer_prise_en_charge(&sys, &id_d, &id_b) == 1); /* prend patient 4 (P3) -> Box 5 */

    /* Ajout patient 10, soin termine, puis suppression patient 10 */
    Patient p_del = {10, "Temp", "Del", 22, "000", "A+", ""};
    sys.patients = inserer_patient(sys.patients, p_del);
    Admission a_del = {10, 10, "Malaise", PRIO_MODERE, base, base, STATUT_EN_ATTENTE, 0};
    enfiler_admission(sys.files, a_del);
    assert(demarrer_prise_en_charge(&sys, &id_d, &id_b) == 1); /* prend patient 10 (P3) -> Box 6 */
    assert(terminer_prise_en_charge(&sys, id_d, "Dr. X", "Pneumopathie", "Amoxicilline 1g x3/j", SORTIE_HOSPITALISATION) == 1);
    sup = 0;
    sys.patients = supprimer_patient(sys.patients, 10, &sup);
    assert(sup == 1);

    /* Patient 1 (dont le dossier #1 est termine) revient en file d'attente avant la sauvegarde */
    Admission a_wait = {11, 1, "Controle", PRIO_URGENT, base, base, STATUT_EN_ATTENTE, 0};
    assert(enfiler_admission(sys.files, a_wait) == 1);

    CREER_DOSSIER("data");
    assert(sauvegarder_donnees_bin(&sys, "data/test_p.dat", "data/test_d.dat") == 1);
    assert(exporter_rapport_txt(&sys, "data/test_rapport.txt") == 1);

    SystemeUrgences sys2;
    init_sys_test(&sys2);
    assert(charger_donnees_bin(&sys2, "data/test_p.dat", "data/test_d.dat") == 1);
    /* La file d'attente (patient 1 en P2) doit avoir ete restauree ! */
    assert(compter_total_attente(sys2.files) == 1);
    assert(patient_est_en_attente(sys2.files, 1) == 1);
    /* prochain_id_patient doit etre > 10 (ancien patient supprime reference dans un dossier) */
    assert(sys2.prochain_id_patient > 10);
    /* L'ordre de la liste des dossiers doit etre preserve (ainsi que orientation & prescription) */
    assert(sys2.dossiers != NULL && sys.dossiers != NULL);
    assert(sys2.dossiers->data.id_dossier == sys.dossiers->data.id_dossier);
    NoeudDossier *d_hosp = trouver_dossier(sys2.dossiers, id_d);
    assert(d_hosp != NULL && d_hosp->data.orientation == SORTIE_HOSPITALISATION);
    assert(strcmp(d_hosp->data.prescription, "Amoxicilline 1g x3/j") == 0);

    Statistiques st2 = calculer_statistiques(&sys2);
    assert(st2.sorties_par_type[SORTIE_DOMICILE - 1] == 1);
    assert(st2.sorties_par_type[SORTIE_HOSPITALISATION - 1] == 1);

    /* Test saturation */
    int alerte = 0;
    float sat = calculer_saturation(sys2.files, sys2.boxes, MAX_BOXES, &alerte);
    assert(sat >= 0.0f && sat <= 100.0f);

    /* Si le fichier patients.dat est coupe en plein milieu, ca ne doit pas boucler ni planter */
    FILE *f_corrupt = fopen("data/test_p.dat", "wb");
    assert(f_corrupt != NULL);
    int fake_count = 100;
    fwrite(&fake_count, sizeof(int), 1, f_corrupt);
    fclose(f_corrupt);
    SystemeUrgences sys3;
    init_sys_test(&sys3);
    assert(charger_donnees_bin(&sys3, "data/test_p.dat", "data/test_d.dat") == 1);
    assert(taille_arbre_patients(sys3.patients) == 0);
    lib_sys(&sys3);

    /* Test guard taille_msg <= 0 */
    assert(annuler_derniere_action(&sys2, msg, 0) == 0);

    /* 5. Test escalade manuelle sur un ticket precis et apercu du prochain patient appelable */
    SystemeUrgences sys4;
    init_sys_test(&sys4);
    Admission empty_adm;
    int next_box = -1;
    assert(consulter_prochain_dispatchable(&sys4, &empty_adm, &next_box) == 0);

    Admission ap1 = {1, 1, "Choc", PRIO_CRITIQUE, base, base, STATUT_EN_ATTENTE, 0};
    Admission ap1_b = {2, 2, "Detresse", PRIO_CRITIQUE, base, base, STATUT_EN_ATTENTE, 0};
    Admission ap1_c = {3, 3, "Trauma", PRIO_CRITIQUE, base, base, STATUT_EN_ATTENTE, 0};
    Admission ap4 = {4, 4, "Fievre", PRIO_MINEUR, base, base, STATUT_EN_ATTENTE, 0};
    enfiler_admission(sys4.files, ap1);
    enfiler_admission(sys4.files, ap1_b);
    enfiler_admission(sys4.files, ap1_c);
    enfiler_admission(sys4.files, ap4);

    assert(escalader_admission_par_id(sys4.files, 4, base + 10) == 1); /* P4 -> P3 */
    assert(escalader_admission_par_id(sys4.files, 1, base + 10) == 0); /* P1 deja max */
    assert(escalader_admission_par_id(sys4.files, 999, base + 10) == 0);

    assert(demarrer_prise_en_charge(&sys4, &id_d, &id_b) == 1); /* Box 1 */
    assert(demarrer_prise_en_charge(&sys4, &id_d, &id_b) == 1); /* Box 2 */
    /* P1 #3 bloque sur Rea pleine -> consulter_prochain_dispatchable doit proposer admission #4 (P3) en Box 5 (idx 4) */
    Admission preview;
    assert(consulter_prochain_dispatchable(&sys4, &preview, &next_box) == 1);
    assert(preview.id_admission == 4 && preview.priorite == PRIO_MODERE && next_box == 4);
    lib_sys(&sys4);

    /* 6. Test retrait precis (tete, milieu, queue), defilement FIFO et secours de box */
    SystemeUrgences sys5;
    init_sys_test(&sys5);
    Admission q1 = {10, 1, "M1", PRIO_URGENT, base, base, STATUT_EN_ATTENTE, 0};
    Admission q2 = {11, 2, "M2", PRIO_URGENT, base, base, STATUT_EN_ATTENTE, 0};
    Admission q3 = {12, 3, "M3", PRIO_URGENT, base, base, STATUT_EN_ATTENTE, 0};
    Admission q4 = {13, 4, "M4", PRIO_MINEUR, base, base, STATUT_EN_ATTENTE, 0};
    enfiler_admission(sys5.files, q1);
    enfiler_admission(sys5.files, q2);
    enfiler_admission(sys5.files, q3);
    enfiler_admission(sys5.files, q4);
    assert(retirer_admission_par_id(sys5.files, 11) == 1); /* milieu */
    assert(retirer_admission_par_id(sys5.files, 10) == 1); /* tete */
    assert(retirer_admission_par_id(sys5.files, 999) == 0);
    Admission out_q;
    assert(defiler_prochain_patient(sys5.files, &out_q) == 1 && out_q.id_admission == 12);
    assert(defiler_prochain_patient(sys5.files, &out_q) == 1 && out_q.id_admission == 13);
    assert(defiler_prochain_patient(sys5.files, &out_q) == 0);

    /* P2 en secours vers Rea si Box 3-4 occupes ; P3 en secours vers Urgence si Box 5-6 occupes */
    affecter_box(&sys5.boxes[2], 1, 1); /* Box 3 Urgence 1 */
    affecter_box(&sys5.boxes[3], 2, 2); /* Box 4 Urgence 2 */
    assert(trouver_box_compatible(sys5.boxes, MAX_BOXES, PRIO_URGENT) == 0); /* Box 1 Rea A */
    affecter_box(&sys5.boxes[4], 3, 3); /* Box 5 Consult 1 */
    affecter_box(&sys5.boxes[5], 4, 4); /* Box 6 Consult 2 */
    assert(trouver_box_compatible(sys5.boxes, MAX_BOXES, PRIO_MODERE) == -1); /* plus de Consult ni Urgence */
    lib_sys(&sys5);

    lib_sys(&sys);
    lib_sys(&sys2);

    /* Nettoyage des fichiers temporaires de test */
    remove("data/test_p.dat");
    remove("data/test_d.dat");
    remove("data/test_rapport.txt");

    printf("TOUS LES TESTS BACKEND ONT REUSSI !\n");
    return 0;
}
