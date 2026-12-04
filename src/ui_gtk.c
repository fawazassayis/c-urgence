#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_gtk.h"
#include "patient_abr.h"
#include "file_priorite.h"
#include "soins_dossiers.h"
#include "modules_comp.h"

/* Palette RGB native utilisee par Cairo pour dessiner fonds et bordures */
typedef struct {
    double r, g, b;    /* Couleur de fond */
    double br, bg, bb; /* Couleur de bordure */
} CouleurCarte;

static const CouleurCarte COL_FOND_FENETRE = {0.96, 0.97, 0.98, 0.96, 0.97, 0.98};
static const CouleurCarte COL_KPI_CARD     = {1.00, 1.00, 1.00, 0.86, 0.88, 0.91};
static const CouleurCarte COL_BAN_NORMAL   = {0.90, 0.96, 0.92, 0.51, 0.79, 0.58};
static const CouleurCarte COL_BAN_TENDU    = {1.00, 0.97, 0.88, 0.99, 0.84, 0.39};
static const CouleurCarte COL_BAN_CRITIQUE = {0.99, 0.91, 0.90, 0.95, 0.55, 0.51};
static const CouleurCarte COL_BOX_LIBRE    = {0.93, 0.97, 0.93, 0.30, 0.69, 0.31};
static const CouleurCarte COL_BOX_OCCUPE   = {0.99, 0.93, 0.92, 0.90, 0.22, 0.21};

typedef struct {
    SystemeUrgences *sys;
    GtkWidget *window;
    GtkWidget *banner_box;
    GtkWidget *lbl_banner;
    GtkWidget *lbl_status;
    guint timer_id;

    /* Tableau de bord */
    GtkWidget *lbl_kpi_attente;
    GtkWidget *lbl_kpi_soins;
    GtkWidget *lbl_kpi_termines;
    GtkWidget *lbl_kpi_temps;
    GtkWidget *chk_demo;

    /* Onglet Patients (ABR) */
    GtkListStore *store_patients;
    GtkWidget *tree_patients;
    GtkWidget *ent_p_nom, *ent_p_prenom, *spin_p_age, *ent_p_tel, *ent_p_sang, *ent_p_ant;

    /* Onglet Admissions & File */
    GtkListStore *store_file;
    GtkWidget *spin_adm_pid;
    GtkWidget *combo_adm_prio;
    GtkWidget *ent_adm_motif;

    /* Onglet Prises en charge & Box */
    GtkWidget *box_cards[MAX_BOXES];
    GtkWidget *box_labels[MAX_BOXES];
    GtkWidget *box_buttons[MAX_BOXES];

    /* Onglet Dossiers & Stats */
    GtkListStore *store_dossiers;
    GtkWidget *lbl_stats_detail;
} AppUI;

static void rafraichir_tout(AppUI *ui);

/* Callback Cairo generique pour peindre un fond et une bordure */
static gboolean on_draw_carte(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)data;
    const CouleurCarte *c = (const CouleurCarte *)g_object_get_data(G_OBJECT(w), "carte_couleur");
    if (c == NULL) {
        return FALSE;
    }
    int width = gtk_widget_get_allocated_width(w);
    int height = gtk_widget_get_allocated_height(w);

    cairo_set_source_rgb(cr, c->r, c->g, c->b);
    cairo_rectangle(cr, 0, 0, width, height);
    cairo_fill(cr);

    cairo_set_source_rgb(cr, c->br, c->bg, c->bb);
    cairo_set_line_width(cr, 2.0);
    cairo_rectangle(cr, 1.0, 1.0, width - 2.0, height - 2.0);
    cairo_stroke(cr);
    return FALSE;
}

static void definir_couleur_carte(GtkWidget *w, const CouleurCarte *col) {
    g_object_set_data(G_OBJECT(w), "carte_couleur", (gpointer)col);
    gtk_widget_queue_draw(w);
}

/* Cree un bouton GTK natif avec texte mis en forme via Pango Markup */
static GtkWidget *creer_bouton_colore(const char *texte, const char *couleur_hex) {
    GtkWidget *btn = gtk_button_new();
    GtkWidget *lbl = gtk_label_new(NULL);
    char *markup = g_markup_printf_escaped("<span weight='bold' foreground='%s'>%s</span>", couleur_hex, texte);
    gtk_label_set_markup(GTK_LABEL(lbl), markup);
    g_free(markup);
    gtk_container_add(GTK_CONTAINER(btn), lbl);
    return btn;
}

static void afficher_info(AppUI *ui, const char *msg) {
    char *markup = g_markup_printf_escaped("<span foreground='#3c4043'>%s</span>", msg);
    gtk_label_set_markup(GTK_LABEL(ui->lbl_status), markup);
    g_free(markup);
}

static void afficher_alerte(AppUI *ui, const char *titre, const char *msg) {
    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(ui->window), GTK_DIALOG_MODAL,
        GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "%s", msg
    );
    gtk_window_set_title(GTK_WINDOW(dlg), titre);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static void ajouter_colonne_texte(GtkWidget *tree, const char *titre, int col_id) {
    GtkCellRenderer *r = gtk_cell_renderer_text_new();
    GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(titre, r, "text", col_id, NULL);
    gtk_tree_view_column_set_resizable(col, TRUE);
    gtk_tree_view_append_column(GTK_TREE_VIEW(tree), col);
}

/* Callback de parcours infixe de l'ABR pour remplir la table des patients */
static void cb_remplir_patient(const Patient *p, void *user_data) {
    GtkListStore *store = GTK_LIST_STORE(user_data);
    GtkTreeIter it;
    gtk_list_store_append(store, &it);
    gtk_list_store_set(store, &it,
        0, p->id,
        1, p->nom,
        2, p->prenom,
        3, p->age,
        4, p->groupe_sanguin,
        5, p->telephone,
        6, p->antecedents,
        -1);
}

static void rafraichir_tout(AppUI *ui) {
    SystemeUrgences *sys = ui->sys;
    Statistiques st = calculer_statistiques(sys);
    int alerte = 0;
    float sat = calculer_saturation(sys->files, sys->boxes, MAX_BOXES, &alerte);

    /* 1. Bandeau de saturation (Cairo + Pango Markup) */
    const char *etat_txt = (alerte == 2) ? "CRITIQUE" : (alerte == 1 ? "TENDU" : "NORMAL");
    const char *fg_hex   = (alerte == 2) ? "#c5221f"  : (alerte == 1 ? "#b06000" : "#137333");
    const CouleurCarte *ban_col = (alerte == 2) ? &COL_BAN_CRITIQUE : (alerte == 1 ? &COL_BAN_TENDU : &COL_BAN_NORMAL);

    definir_couleur_carte(ui->banner_box, ban_col);
    char *markup = g_markup_printf_escaped(
        "<span weight='bold' foreground='%s'>Etat du service : %s  |  Saturation : %.1f%%  |  File : %d  |  Box occupes : %d/%d  |  Actions Undo : %d</span>",
        fg_hex, etat_txt, sat, st.en_attente_total,
        compter_boxes_occupes(sys->boxes, MAX_BOXES), MAX_BOXES, sys->pile_undo.taille);
    gtk_label_set_markup(GTK_LABEL(ui->lbl_banner), markup);
    g_free(markup);

    /* 2. KPIs Tableau de bord (Pango Markup) */
    markup = g_markup_printf_escaped("<span size='xx-large' weight='bold' foreground='#1b2a4a'>%d</span>", st.en_attente_total);
    gtk_label_set_markup(GTK_LABEL(ui->lbl_kpi_attente), markup);
    g_free(markup);

    markup = g_markup_printf_escaped("<span size='xx-large' weight='bold' foreground='#1b2a4a'>%d / %d</span>", st.en_cours, MAX_BOXES);
    gtk_label_set_markup(GTK_LABEL(ui->lbl_kpi_soins), markup);
    g_free(markup);

    markup = g_markup_printf_escaped("<span size='xx-large' weight='bold' foreground='#137333'>%d</span>", st.termines);
    gtk_label_set_markup(GTK_LABEL(ui->lbl_kpi_termines), markup);
    g_free(markup);

    markup = g_markup_printf_escaped("<span size='xx-large' weight='bold' foreground='#1a73e8'>%.1f min</span>", st.temps_attente_moyen_min);
    gtk_label_set_markup(GTK_LABEL(ui->lbl_kpi_temps), markup);
    g_free(markup);

    /* 3. Liste des patients (parcours infixe ABR -> trie par ID) */
    gtk_list_store_clear(ui->store_patients);
    parcours_infixe_patients(sys->patients, cb_remplir_patient, ui->store_patients);

    /* 4. File d'attente (P1 -> P4) avec couleur native par cellule */
    gtk_list_store_clear(ui->store_file);
    time_t now = time(NULL);
    const char *couleurs[NB_PRIORITES] = {"#fce8e6", "#fef0e6", "#fef7e0", "#e6f4ea"};
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        NoeudFile *cur = sys->files[i].tete;
        while (cur != NULL) {
            NoeudPatient *np = rechercher_patient(sys->patients, cur->data.id_patient);
            char nom_complet[110];
            if (np) snprintf(nom_complet, sizeof(nom_complet), "%s %s", np->data.nom, np->data.prenom);
            else snprintf(nom_complet, sizeof(nom_complet), "Patient #%d", cur->data.id_patient);

            int sec = (int)difftime(now, cur->data.heure_arrivee);
            if (sec < 0) sec = 0;
            char att[40];
            snprintf(att, sizeof(att), "%d min %02d s%s", sec / 60, sec % 60, cur->data.escalade ? " [ESC]" : "");

            GtkTreeIter it;
            gtk_list_store_append(ui->store_file, &it);
            gtk_list_store_set(ui->store_file, &it,
                0, cur->data.id_admission,
                1, priorite_label(cur->data.priorite),
                2, cur->data.id_patient,
                3, nom_complet,
                4, cur->data.motif,
                5, att,
                6, couleurs[i],
                -1);
            cur = cur->suivant;
        }
    }

    /* 5. Grille des 6 box de soins (Cairo + Pango Markup) */
    for (i = 0; i < MAX_BOXES; i++) {
        BoxSoins *b = &sys->boxes[i];
        definir_couleur_carte(ui->box_cards[i], b->occupe ? &COL_BOX_OCCUPE : &COL_BOX_LIBRE);

        if (b->occupe) {
            NoeudPatient *np = rechercher_patient(sys->patients, b->id_patient);
            markup = g_markup_printf_escaped(
                "<b>%s</b>\n<span size='small' foreground='#5f6368'>[%s]</span>\n"
                "<span weight='bold' foreground='#c5221f'>OCCUPE - Dossier #%d</span>\n"
                "Patient : %s %s",
                b->nom, type_box_label(b->type), b->id_dossier,
                np ? np->data.nom : "?", np ? np->data.prenom : "");
        } else {
            markup = g_markup_printf_escaped(
                "<b>%s</b>\n<span size='small' foreground='#5f6368'>[%s]</span>\n"
                "<span weight='bold' foreground='#137333'>LIBRE</span>",
                b->nom, type_box_label(b->type));
        }
        gtk_label_set_markup(GTK_LABEL(ui->box_labels[i]), markup);
        g_free(markup);
        gtk_widget_set_sensitive(ui->box_buttons[i], b->occupe);
    }

    /* 6. Dossiers & Statistiques */
    gtk_list_store_clear(ui->store_dossiers);
    NoeudDossier *nd = sys->dossiers;
    while (nd != NULL) {
        NoeudPatient *np = rechercher_patient(sys->patients, nd->data.id_patient);
        char nom_c[110];
        if (np) snprintf(nom_c, sizeof(nom_c), "%s %s", np->data.nom, np->data.prenom);
        else snprintf(nom_c, sizeof(nom_c), "ID #%d", nd->data.id_patient);

        GtkTreeIter it;
        gtk_list_store_append(ui->store_dossiers, &it);
        gtk_list_store_set(ui->store_dossiers, &it,
            0, nd->data.id_dossier,
            1, nom_c,
            2, priorite_label(nd->data.priorite),
            3, nd->data.id_box,
            4, nd->data.statut == STATUT_TERMINE ? "Termine" : "En cours",
            5, nd->data.medecin,
            6, nd->data.diagnostic,
            -1);
        nd = nd->suivant;
    }

    markup = g_markup_printf_escaped(
        "<b>Total patients (ABR) :</b> %d   |   <b>En attente :</b> P1: %d, P2: %d, P3: %d, P4: %d   |   <b>En cours :</b> %d   |   <b>Termines :</b> %d",
        st.total_patients, st.en_attente_par_prio[0], st.en_attente_par_prio[1],
        st.en_attente_par_prio[2], st.en_attente_par_prio[3], st.en_cours, st.termines);
    gtk_label_set_markup(GTK_LABEL(ui->lbl_stats_detail), markup);
    g_free(markup);
}

/* ==================== CALLBACKS ACTIONS ==================== */

static void on_selection_patient(GtkTreeSelection *sel, gpointer data) {
    AppUI *ui = (AppUI *)data;
    GtkTreeModel *model;
    GtkTreeIter it;
    if (!gtk_tree_selection_get_selected(sel, &model, &it)) return;

    int id = 0;
    gtk_tree_model_get(model, &it, 0, &id, -1);
    NoeudPatient *np = rechercher_patient(ui->sys->patients, id);
    if (np == NULL) return;

    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_nom), np->data.nom);
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_prenom), np->data.prenom);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->spin_p_age), np->data.age);
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_tel), np->data.telephone);
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_sang), np->data.groupe_sanguin);
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_ant), np->data.antecedents);
}

static void on_ajouter_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    const char *nom = gtk_entry_get_text(GTK_ENTRY(ui->ent_p_nom));
    const char *prenom = gtk_entry_get_text(GTK_ENTRY(ui->ent_p_prenom));
    if (!nom[0] || !prenom[0]) {
        afficher_alerte(ui, "Validation", "Le nom et le prenom sont obligatoires.");
        return;
    }

    Patient p;
    memset(&p, 0, sizeof(Patient));
    p.id = ui->sys->prochain_id_patient++;
    strncpy(p.nom, nom, MAX_NOM - 1);
    strncpy(p.prenom, prenom, MAX_NOM - 1);
    p.age = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(ui->spin_p_age));
    strncpy(p.telephone, gtk_entry_get_text(GTK_ENTRY(ui->ent_p_tel)), MAX_TEL - 1);
    strncpy(p.groupe_sanguin, gtk_entry_get_text(GTK_ENTRY(ui->ent_p_sang)), MAX_SANG - 1);
    strncpy(p.antecedents, gtk_entry_get_text(GTK_ENTRY(ui->ent_p_ant)), MAX_TEXTE - 1);

    ui->sys->patients = inserer_patient(ui->sys->patients, p);
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_nom), "");
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_prenom), "");
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_tel), "");
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_ant), "");

    char msg[120];
    snprintf(msg, sizeof(msg), "Patient #%d (%s %s) ajoute dans l'ABR.", p.id, p.nom, p.prenom);
    afficher_info(ui, msg);
    rafraichir_tout(ui);
}

static void on_modifier_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(ui->tree_patients));
    GtkTreeModel *model;
    GtkTreeIter it;
    if (!gtk_tree_selection_get_selected(sel, &model, &it)) {
        afficher_alerte(ui, "Selection", "Selectionnez d'abord un patient a modifier.");
        return;
    }

    Patient p;
    memset(&p, 0, sizeof(Patient));
    gtk_tree_model_get(model, &it, 0, &p.id, -1);
    strncpy(p.nom, gtk_entry_get_text(GTK_ENTRY(ui->ent_p_nom)), MAX_NOM - 1);
    strncpy(p.prenom, gtk_entry_get_text(GTK_ENTRY(ui->ent_p_prenom)), MAX_NOM - 1);
    p.age = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(ui->spin_p_age));
    strncpy(p.telephone, gtk_entry_get_text(GTK_ENTRY(ui->ent_p_tel)), MAX_TEL - 1);
    strncpy(p.groupe_sanguin, gtk_entry_get_text(GTK_ENTRY(ui->ent_p_sang)), MAX_SANG - 1);
    strncpy(p.antecedents, gtk_entry_get_text(GTK_ENTRY(ui->ent_p_ant)), MAX_TEXTE - 1);

    if (modifier_patient(ui->sys->patients, p)) {
        afficher_info(ui, "Fiche patient mise a jour dans l'ABR.");
        rafraichir_tout(ui);
    }
}

static void on_supprimer_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(ui->tree_patients));
    GtkTreeModel *model;
    GtkTreeIter it;
    if (!gtk_tree_selection_get_selected(sel, &model, &it)) {
        afficher_alerte(ui, "Selection", "Selectionnez d'abord un patient dans la liste.");
        return;
    }
    int id = 0;
    gtk_tree_model_get(model, &it, 0, &id, -1);

    if (patient_est_en_attente(ui->sys->files, id) || patient_est_en_soin(ui->sys->dossiers, id)) {
        afficher_alerte(ui, "Suppression refusee", "Ce patient est actuellement en attente ou en cours de soin.");
        return;
    }
    int sup = 0;
    ui->sys->patients = supprimer_patient(ui->sys->patients, id, &sup);
    if (sup) {
        afficher_info(ui, "Patient supprime de l'ABR.");
        rafraichir_tout(ui);
    }
}

static void on_admettre_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    int pid = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(ui->spin_adm_pid));
    if (rechercher_patient(ui->sys->patients, pid) == NULL) {
        afficher_alerte(ui, "Patient introuvable", "Aucun patient ne correspond a cet ID dans l'ABR.");
        return;
    }
    if (patient_est_en_attente(ui->sys->files, pid) || patient_est_en_soin(ui->sys->dossiers, pid)) {
        afficher_alerte(ui, "Deja pris en compte", "Ce patient est deja en file d'attente ou en cours de soin.");
        return;
    }

    const char *motif = gtk_entry_get_text(GTK_ENTRY(ui->ent_adm_motif));
    if (!motif[0]) {
        afficher_alerte(ui, "Validation", "Veuillez saisir le motif d'admission.");
        return;
    }

    Admission adm;
    memset(&adm, 0, sizeof(Admission));
    adm.id_admission = ui->sys->prochain_id_admission++;
    adm.id_patient = pid;
    strncpy(adm.motif, motif, MAX_TEXTE - 1);
    adm.priorite = (Priorite)(gtk_combo_box_get_active(GTK_COMBO_BOX(ui->combo_adm_prio)) + 1);
    adm.heure_arrivee = time(NULL);
    adm.statut = STATUT_EN_ATTENTE;
    adm.escalade = 0;

    enfiler_admission(ui->sys->files, adm);

    ActionUndo act;
    act.type = ACTION_ADMISSION;
    act.admission = adm;
    act.id_dossier = -1;
    act.id_box = -1;
    pile_push(&ui->sys->pile_undo, act);

    gtk_entry_set_text(GTK_ENTRY(ui->ent_adm_motif), "");
    afficher_info(ui, "Patient admis dans la file de priorite.");
    rafraichir_tout(ui);
}

static void on_appeler_suivant(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    int id_d = 0, id_b = 0;
    int res = demarrer_prise_en_charge(ui->sys, &id_d, &id_b);
    if (res == 0) {
        afficher_alerte(ui, "File vide", "Aucun patient en attente dans les files.");
    } else if (res == -1) {
        afficher_alerte(ui, "Box indisponible", "Aucun box libre compatible avec la priorite du prochain patient.");
    } else {
        char msg[120];
        snprintf(msg, sizeof(msg), "Dossier #%d ouvert -> Patient affecte au Box %d.", id_d, id_b);
        afficher_info(ui, msg);
        rafraichir_tout(ui);
    }
}

static void on_terminer_box(GtkWidget *w, gpointer data) {
    AppUI *ui = (AppUI *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "box_idx"));
    BoxSoins *b = &ui->sys->boxes[idx];
    if (!b->occupe) return;

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Cloturer la prise en charge", GTK_WINDOW(ui->window), GTK_DIALOG_MODAL,
        "Annuler", GTK_RESPONSE_CANCEL, "Terminer le soin", GTK_RESPONSE_ACCEPT, NULL
    );
    GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);

    GtkWidget *ent_med = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(ent_med), "Dr. Ben Salem");
    GtkWidget *ent_diag = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ent_diag), "Diagnostic et traitement effectue...");

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Medecin :"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ent_med, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Diagnostic :"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ent_diag, 1, 1, 1, 1);
    gtk_container_add(GTK_CONTAINER(area), grid);
    gtk_widget_show_all(dlg);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        terminer_prise_en_charge(ui->sys, b->id_dossier,
                                 gtk_entry_get_text(GTK_ENTRY(ent_med)),
                                 gtk_entry_get_text(GTK_ENTRY(ent_diag)));
        afficher_info(ui, "Soin cloture et box libere.");
        rafraichir_tout(ui);
    }
    gtk_widget_destroy(dlg);
}

static void on_verifier_escalades(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    int n = verifier_et_escalader(ui->sys->files, time(NULL), ui->sys->mode_demo_escalade);
    char msg[120];
    snprintf(msg, sizeof(msg), n > 0 ? "%d patient(s) escalade(s) vers une priorite superieure !" : "Aucune escalade necessaire pour le moment.", n);
    afficher_info(ui, msg);
    rafraichir_tout(ui);
}

static void on_undo(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    char msg[150];
    annuler_derniere_action(ui->sys, msg, sizeof(msg));
    afficher_info(ui, msg);
    rafraichir_tout(ui);
}

static void on_toggle_demo(GtkToggleButton *btn, gpointer data) {
    AppUI *ui = (AppUI *)data;
    ui->sys->mode_demo_escalade = gtk_toggle_button_get_active(btn) ? 1 : 0;
    afficher_info(ui, ui->sys->mode_demo_escalade
                  ? "Mode demo active : escalade automatique toutes les 10-20s."
                  : "Mode reel active : escalade toutes les 10-30 min.");
}

static void on_exporter_rapport(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    if (exporter_rapport_txt(ui->sys, "data/rapport_urgences.txt")) {
        afficher_alerte(ui, "Export reussi", "Rapport exporte dans data/rapport_urgences.txt");
    } else {
        afficher_alerte(ui, "Erreur", "Impossible d'ecrire dans data/rapport_urgences.txt");
    }
}

static gboolean on_timer_tick(gpointer data) {
    AppUI *ui = (AppUI *)data;
    int n = verifier_et_escalader(ui->sys->files, time(NULL), ui->sys->mode_demo_escalade);
    if (n > 0) {
        char msg[120];
        snprintf(msg, sizeof(msg), "[Auto] %d patient(s) escalade(s) (anti-famine).", n);
        afficher_info(ui, msg);
    }
    rafraichir_tout(ui);
    return G_SOURCE_CONTINUE;
}

static void on_window_destroy(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    if (ui->timer_id > 0) {
        g_source_remove(ui->timer_id);
        ui->timer_id = 0;
    }
}

/* ==================== CONSTRUCTION DES ONGLETS ==================== */

static GtkWidget *creer_kpi_card(const char *titre, GtkWidget **val_label) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(box), 14);
    definir_couleur_carte(box, &COL_KPI_CARD);
    g_signal_connect(box, "draw", G_CALLBACK(on_draw_carte), NULL);

    GtkWidget *lbl_titre = gtk_label_new(NULL);
    char *m = g_markup_printf_escaped("<span foreground='#5f6368' weight='bold'>%s</span>", titre);
    gtk_label_set_markup(GTK_LABEL(lbl_titre), m);
    g_free(m);

    *val_label = gtk_label_new("0");
    gtk_box_pack_start(GTK_BOX(box), lbl_titre, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), *val_label, FALSE, FALSE, 0);
    return box;
}

static GtkWidget *construire_onglet_dashboard(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 14);

    GtkWidget *hbox_kpi = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_set_homogeneous(GTK_BOX(hbox_kpi), TRUE);
    gtk_box_pack_start(GTK_BOX(hbox_kpi), creer_kpi_card("En attente", &ui->lbl_kpi_attente), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox_kpi), creer_kpi_card("Box occupes", &ui->lbl_kpi_soins), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox_kpi), creer_kpi_card("Soins termines", &ui->lbl_kpi_termines), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox_kpi), creer_kpi_card("Attente moyenne", &ui->lbl_kpi_temps), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), hbox_kpi, FALSE, FALSE, 0);

    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *btn_call = creer_bouton_colore("Appeler Patient Suivant", "#1a73e8");
    g_signal_connect(btn_call, "clicked", G_CALLBACK(on_appeler_suivant), ui);

    GtkWidget *btn_esc = creer_bouton_colore("Verifier Escalades", "#b06000");
    g_signal_connect(btn_esc, "clicked", G_CALLBACK(on_verifier_escalades), ui);

    GtkWidget *btn_undo = creer_bouton_colore("Annuler derniere action (Undo)", "#5f6368");
    g_signal_connect(btn_undo, "clicked", G_CALLBACK(on_undo), ui);

    GtkWidget *btn_exp = creer_bouton_colore("Exporter Rapport (.txt)", "#137333");
    g_signal_connect(btn_exp, "clicked", G_CALLBACK(on_exporter_rapport), ui);

    gtk_box_pack_start(GTK_BOX(actions), btn_call, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), btn_esc, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), btn_undo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), btn_exp, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), actions, FALSE, FALSE, 0);

    ui->chk_demo = gtk_check_button_new_with_label("Mode demo soutenance (escalade rapide : 10s / 15s / 20s au lieu de 10-30 min)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->chk_demo), ui->sys->mode_demo_escalade);
    g_signal_connect(ui->chk_demo, "toggled", G_CALLBACK(on_toggle_demo), ui);
    gtk_box_pack_start(GTK_BOX(vbox), ui->chk_demo, FALSE, FALSE, 0);

    return vbox;
}

static GtkWidget *construire_onglet_patients(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 10);

    GtkWidget *frame = gtk_frame_new(" Fiche Patient ");
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 8);
    gtk_container_add(GTK_CONTAINER(frame), grid);

    ui->ent_p_nom = gtk_entry_new();
    ui->ent_p_prenom = gtk_entry_new();
    ui->spin_p_age = gtk_spin_button_new_with_range(0, 120, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->spin_p_age), 30);
    ui->ent_p_tel = gtk_entry_new();
    ui->ent_p_sang = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_sang), "O+");
    ui->ent_p_ant = gtk_entry_new();

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Nom:"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_nom, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Prenom:"), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_prenom, 3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Age:"), 4, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->spin_p_age, 5, 0, 1, 1);

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Tel:"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_tel, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Sang:"), 2, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_sang, 3, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Antecedents:"), 4, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_ant, 5, 1, 1, 1);

    GtkWidget *btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *btn_add = creer_bouton_colore("Ajouter Patient", "#1a73e8");
    g_signal_connect(btn_add, "clicked", G_CALLBACK(on_ajouter_patient), ui);

    GtkWidget *btn_mod = creer_bouton_colore("Modifier Selectionne", "#137333");
    g_signal_connect(btn_mod, "clicked", G_CALLBACK(on_modifier_patient), ui);

    GtkWidget *btn_del = creer_bouton_colore("Supprimer Selectionne", "#c5221f");
    g_signal_connect(btn_del, "clicked", G_CALLBACK(on_supprimer_patient), ui);

    gtk_box_pack_start(GTK_BOX(btns), btn_add, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(btns), btn_mod, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(btns), btn_del, FALSE, FALSE, 0);

    ui->store_patients = gtk_list_store_new(7, G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING,
                                            G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    ui->tree_patients = gtk_tree_view_new_with_model(GTK_TREE_MODEL(ui->store_patients));
    ajouter_colonne_texte(ui->tree_patients, "ID", 0);
    ajouter_colonne_texte(ui->tree_patients, "Nom", 1);
    ajouter_colonne_texte(ui->tree_patients, "Prenom", 2);
    ajouter_colonne_texte(ui->tree_patients, "Age", 3);
    ajouter_colonne_texte(ui->tree_patients, "Sang", 4);
    ajouter_colonne_texte(ui->tree_patients, "Telephone", 5);
    ajouter_colonne_texte(ui->tree_patients, "Antecedents", 6);

    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(ui->tree_patients));
    g_signal_connect(sel, "changed", G_CALLBACK(on_selection_patient), ui);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), ui->tree_patients);

    gtk_box_pack_start(GTK_BOX(vbox), frame, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), btns, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
    return vbox;
}

static GtkWidget *construire_onglet_admissions(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 10);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    ui->spin_adm_pid = gtk_spin_button_new_with_range(1, 99999, 1);
    ui->combo_adm_prio = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_adm_prio), "P1 - Critique (Rouge)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_adm_prio), "P2 - Urgent (Orange)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_adm_prio), "P3 - Modere (Jaune)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_adm_prio), "P4 - Mineur (Vert)");
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui->combo_adm_prio), 2);

    ui->ent_adm_motif = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->ent_adm_motif), "Motif d'urgence...");

    GtkWidget *btn_adm = creer_bouton_colore("Admettre en File", "#1a73e8");
    g_signal_connect(btn_adm, "clicked", G_CALLBACK(on_admettre_patient), ui);

    gtk_box_pack_start(GTK_BOX(hbox), gtk_label_new("ID Patient:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), ui->spin_adm_pid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), ui->combo_adm_prio, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), ui->ent_adm_motif, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), btn_adm, FALSE, FALSE, 0);

    ui->store_file = gtk_list_store_new(7, G_TYPE_INT, G_TYPE_STRING, G_TYPE_INT,
                                        G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    GtkWidget *tree = gtk_tree_view_new_with_model(GTK_TREE_MODEL(ui->store_file));
    const char *titres[6] = {"Adm #", "Priorite", "ID Patient", "Patient", "Motif", "Attente"};
    int c;
    for (c = 0; c < 6; c++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(
            titres[c], r, "text", c, "cell-background", 6, NULL);
        gtk_tree_view_column_set_resizable(col, TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(tree), col);
    }

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), tree);

    gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
    return vbox;
}

static GtkWidget *construire_onglet_box(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 12);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *btn_call = creer_bouton_colore("Appeler Prochain Patient -> Affecter Box Compatible", "#1a73e8");
    g_signal_connect(btn_call, "clicked", G_CALLBACK(on_appeler_suivant), ui);

    GtkWidget *btn_undo = creer_bouton_colore("Annuler derniere action (Undo)", "#5f6368");
    g_signal_connect(btn_undo, "clicked", G_CALLBACK(on_undo), ui);

    gtk_box_pack_start(GTK_BOX(top), btn_call, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), btn_undo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), top, FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);

    int i;
    for (i = 0; i < MAX_BOXES; i++) {
        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        gtk_container_set_border_width(GTK_CONTAINER(card), 12);
        definir_couleur_carte(card, &COL_BOX_LIBRE);
        g_signal_connect(card, "draw", G_CALLBACK(on_draw_carte), NULL);

        ui->box_cards[i] = card;
        ui->box_labels[i] = gtk_label_new("");
        gtk_label_set_justify(GTK_LABEL(ui->box_labels[i]), GTK_JUSTIFY_CENTER);
        ui->box_buttons[i] = creer_bouton_colore("Terminer le soin", "#c5221f");
        g_object_set_data(G_OBJECT(ui->box_buttons[i]), "box_idx", GINT_TO_POINTER(i));
        g_signal_connect(ui->box_buttons[i], "clicked", G_CALLBACK(on_terminer_box), ui);

        gtk_box_pack_start(GTK_BOX(card), ui->box_labels[i], TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(card), ui->box_buttons[i], FALSE, FALSE, 0);
        gtk_grid_attach(GTK_GRID(grid), card, i % 3, i / 3, 1, 1);
    }

    gtk_box_pack_start(GTK_BOX(vbox), grid, TRUE, TRUE, 0);
    return vbox;
}

static GtkWidget *construire_onglet_dossiers(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 10);

    ui->lbl_stats_detail = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(vbox), ui->lbl_stats_detail, FALSE, FALSE, 0);

    ui->store_dossiers = gtk_list_store_new(7, G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING,
                                            G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    GtkWidget *tree = gtk_tree_view_new_with_model(GTK_TREE_MODEL(ui->store_dossiers));
    ajouter_colonne_texte(tree, "Dossier #", 0);
    ajouter_colonne_texte(tree, "Patient", 1);
    ajouter_colonne_texte(tree, "Priorite", 2);
    ajouter_colonne_texte(tree, "Box", 3);
    ajouter_colonne_texte(tree, "Statut", 4);
    ajouter_colonne_texte(tree, "Medecin", 5);
    ajouter_colonne_texte(tree, "Diagnostic", 6);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), tree);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
    return vbox;
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    AppUI *ui = (AppUI *)user_data;

    ui->window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(ui->window), "ENSI - Gestion des Urgences Hospitalieres");
    gtk_window_set_default_size(GTK_WINDOW(ui->window), 1040, 680);
    g_signal_connect(ui->window, "destroy", G_CALLBACK(on_window_destroy), ui);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(root), 12);
    definir_couleur_carte(root, &COL_FOND_FENETRE);
    g_signal_connect(root, "draw", G_CALLBACK(on_draw_carte), NULL);
    gtk_container_add(GTK_CONTAINER(ui->window), root);

    GtkWidget *title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(title),
        "<span size='x-large' weight='bold' foreground='#1b2a4a'>Gestion des Urgences Hospitalieres - ENSI II1</span>");
    gtk_box_pack_start(GTK_BOX(root), title, FALSE, FALSE, 0);

    ui->banner_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_container_set_border_width(GTK_CONTAINER(ui->banner_box), 8);
    definir_couleur_carte(ui->banner_box, &COL_BAN_NORMAL);
    g_signal_connect(ui->banner_box, "draw", G_CALLBACK(on_draw_carte), NULL);

    ui->lbl_banner = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(ui->banner_box), ui->lbl_banner, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(root), ui->banner_box, FALSE, FALSE, 0);

    GtkWidget *nb = gtk_notebook_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), construire_onglet_dashboard(ui),  gtk_label_new("Tableau de bord"));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), construire_onglet_patients(ui),   gtk_label_new("Patients (ABR)"));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), construire_onglet_admissions(ui), gtk_label_new("Admissions & File"));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), construire_onglet_box(ui),        gtk_label_new("Prises en charge & Box"));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), construire_onglet_dossiers(ui),   gtk_label_new("Dossiers & Stats"));
    gtk_box_pack_start(GTK_BOX(root), nb, TRUE, TRUE, 0);

    ui->lbl_status = gtk_label_new("Pret.");
    gtk_widget_set_halign(ui->lbl_status, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(root), ui->lbl_status, FALSE, FALSE, 0);

    rafraichir_tout(ui);
    ui->timer_id = g_timeout_add_seconds(5, on_timer_tick, ui);
    gtk_widget_show_all(ui->window);
}

int lancer_interface_gtk(SystemeUrgences *sys, int argc, char **argv) {
    AppUI ui;
    memset(&ui, 0, sizeof(AppUI));
    ui.sys = sys;

    GtkApplication *app = gtk_application_new("tn.ensi.urgences", 0);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), &ui);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
