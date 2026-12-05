#ifndef MODULES_COMP_H
#define MODULES_COMP_H

#include "models.h"

/* Module complementaire 1 : anti-famine (escalade auto) et calcul de saturation */
int verifier_et_escalader(FileUrgence files[NB_PRIORITES], time_t maintenant, int mode_demo);
float calculer_saturation(const FileUrgence files[NB_PRIORITES], const BoxSoins boxes[], int nb_boxes, int *niveau_alerte);

/* Module complementaire 2 : gestion des 6 box et pile d'annulation (Undo) */
void init_boxes(BoxSoins boxes[MAX_BOXES]);
int trouver_box_compatible(const BoxSoins boxes[], int nb_boxes, Priorite p);
void affecter_box(BoxSoins *box, int id_dossier, int id_patient);
void liberer_box(BoxSoins boxes[], int nb_boxes, int id_box);
int compter_boxes_occupes(const BoxSoins boxes[], int nb_boxes);

void pile_init(PileActions *p);
int pile_push(PileActions *p, ActionUndo action);
int pile_pop(PileActions *p, ActionUndo *out);
void pile_liberer(PileActions *p);
int annuler_derniere_action(SystemeUrgences *sys, char *message_out, int taille_msg);

#endif
