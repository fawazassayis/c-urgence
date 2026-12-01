#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_gtk.h"
#include "patient_abr.h"
#include "file_priorite.h"

typedef struct {
    SystemeUrgences *sys;
    GtkWidget *window;
    GtkListStore *store_patients;
    GtkWidget *tree_patients;
    GtkWidget *ent_p_nom, *ent_p_prenom, *spin_p_age, *ent_p_tel, *ent_p_sang, *ent_p_ant;
    GtkListStore *store_file;
    GtkWidget *spin_adm_pid, *combo_adm_prio, *ent_adm_motif;
} AppUI;

static void ajouter_colonne_texte(GtkWidget *tree, const char *titre, int col_id) {
    GtkCellRenderer *r = gtk_cell_renderer_text_new();
    GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(titre, r, "text", col_id, NULL);
    gtk_tree_view_column_set_resizable(col, TRUE);
    gtk_tree_view_append_column(GTK_TREE_VIEW(tree), col);
}

static void cb_remplir_patient(const Patient *p, void *user_data) {
    GtkListStore *store = GTK_LIST_STORE(user_data);
    GtkTreeIter it;
    gtk_list_store_append(store, &it);
    gtk_list_store_set(store, &it, 0, p->id, 1, p->nom, 2, p->prenom, 3, p->age,
                       4, p->groupe_sanguin, 5, p->telephone, 6, p->antecedents, -1);
}

static void rafraichir_patients(AppUI *ui) {
    gtk_list_store_clear(ui->store_patients);
    parcours_infixe_patients(ui->sys->patients, cb_remplir_patient, ui->store_patients);
}

static void on_ajouter_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    const char *nom = gtk_entry_get_text(GTK_ENTRY(ui->ent_p_nom));
    const char *prenom = gtk_entry_get_text(GTK_ENTRY(ui->ent_p_prenom));
    if (!nom[0] || !prenom[0]) return;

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
    rafraichir_patients(ui);
}

static GtkWidget *construire_onglet_patients(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 10);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);

    ui->ent_p_nom = gtk_entry_new();
    ui->ent_p_prenom = gtk_entry_new();
    ui->spin_p_age = gtk_spin_button_new_with_range(0, 120, 1);
    ui->ent_p_tel = gtk_entry_new();
    ui->ent_p_sang = gtk_entry_new();
    ui->ent_p_ant = gtk_entry_new();

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Nom:"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_nom, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Prenom:"), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_prenom, 3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Age:"), 4, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->spin_p_age, 5, 0, 1, 1);

    GtkWidget *btn_add = gtk_button_new_with_label("Ajouter Patient");
    g_signal_connect(btn_add, "clicked", G_CALLBACK(on_ajouter_patient), ui);

    ui->store_patients = gtk_list_store_new(7, G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING,
                                            G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    ui->tree_patients = gtk_tree_view_new_with_model(GTK_TREE_MODEL(ui->store_patients));
    ajouter_colonne_texte(ui->tree_patients, "ID", 0);
    ajouter_colonne_texte(ui->tree_patients, "Nom", 1);
    ajouter_colonne_texte(ui->tree_patients, "Prenom", 2);
    ajouter_colonne_texte(ui->tree_patients, "Age", 3);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), ui->tree_patients);
    gtk_box_pack_start(GTK_BOX(vbox), grid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), btn_add, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
    return vbox;
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    AppUI *ui = (AppUI *)user_data;
    ui->window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(ui->window), "ENSI - Gestion des Urgences Hospitalieres");
    gtk_window_set_default_size(GTK_WINDOW(ui->window), 1020, 680);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(root), 12);
    gtk_container_add(GTK_CONTAINER(ui->window), root);

    GtkWidget *nb = gtk_notebook_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), gtk_label_new("Tableau de bord"), gtk_label_new("Tableau de bord"));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), construire_onglet_patients(ui), gtk_label_new("Patients (ABR)"));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), gtk_label_new("Admissions"), gtk_label_new("Admissions & File"));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), gtk_label_new("Box"), gtk_label_new("Soins & Box"));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), gtk_label_new("Dossiers"), gtk_label_new("Dossiers & Stats"));
    gtk_box_pack_start(GTK_BOX(root), nb, TRUE, TRUE, 0);

    rafraichir_patients(ui);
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
