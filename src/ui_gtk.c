#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_gtk.h"

typedef struct {
    double r, g, b;    /* Couleur de fond */
    double br, bg, bb; /* Couleur de bordure */
} CouleurCarte;

static const CouleurCarte COL_NORMAL = {0.90, 0.96, 0.92, 0.51, 0.79, 0.58};

typedef struct {
    SystemeUrgences *sys;
    GtkWidget *window;
    GtkWidget *notebook;
    GtkWidget *banner_box;
    GtkWidget *lbl_banner;
} AppUI;

/* Dessine un fond colore et une bordure directement via Cairo */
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

static void on_activate(GtkApplication *app, gpointer user_data) {
    AppUI *ui = (AppUI *)user_data;

    ui->window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(ui->window), "ENSI - Gestion des Urgences Hospitalieres");
    gtk_window_set_default_size(GTK_WINDOW(ui->window), 1020, 680);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(root), 12);
    gtk_container_add(GTK_CONTAINER(ui->window), root);

    GtkWidget *title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(title),
        "<span size='x-large' weight='bold' foreground='#1b2a4a'>Service des Urgences Hospitalieres</span>");
    gtk_box_pack_start(GTK_BOX(root), title, FALSE, FALSE, 0);

    ui->banner_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_container_set_border_width(GTK_CONTAINER(ui->banner_box), 8);
    g_object_set_data(G_OBJECT(ui->banner_box), "carte_couleur", (gpointer)&COL_NORMAL);
    g_signal_connect(ui->banner_box, "draw", G_CALLBACK(on_draw_carte), NULL);

    ui->lbl_banner = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(ui->lbl_banner),
        "<span weight='bold' foreground='#137333'>Etat du service : NORMAL</span>");
    gtk_box_pack_start(GTK_BOX(ui->banner_box), ui->lbl_banner, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(root), ui->banner_box, FALSE, FALSE, 0);

    ui->notebook = gtk_notebook_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(ui->notebook), gtk_label_new("Tableau de bord"), gtk_label_new("Tableau de bord"));
    gtk_notebook_append_page(GTK_NOTEBOOK(ui->notebook), gtk_label_new("Patients"), gtk_label_new("Patients (ABR)"));
    gtk_notebook_append_page(GTK_NOTEBOOK(ui->notebook), gtk_label_new("Admissions"), gtk_label_new("Admissions & File"));
    gtk_notebook_append_page(GTK_NOTEBOOK(ui->notebook), gtk_label_new("Box"), gtk_label_new("Soins & Box"));
    gtk_notebook_append_page(GTK_NOTEBOOK(ui->notebook), gtk_label_new("Dossiers"), gtk_label_new("Dossiers & Stats"));
    gtk_box_pack_start(GTK_BOX(root), ui->notebook, TRUE, TRUE, 0);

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
