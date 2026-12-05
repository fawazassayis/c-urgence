#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_gtk.h"
#include "patient_abr.h"
#include "file_priorite.h"
#include "soins_dossiers.h"
#include "modules_comp.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Palette de couleurs RGB pour Cairo (fond + bordure des cartes) */
typedef struct {
    double r, g, b;    /* couleur de remplissage */
    double br, bg, bb; /* couleur du contour */
} CouleurCarte;

static const CouleurCarte COL_FOND_FENETRE = {0.98, 0.95, 0.95, 0.98, 0.95, 0.95};
static const CouleurCarte COL_DIALOG_BG    = {0.98, 0.95, 0.95, 0.85, 0.75, 0.75};
static const CouleurCarte COL_DIALOG_HDR   = {0.11, 0.16, 0.29, 0.11, 0.16, 0.29};
static const CouleurCarte COL_KPI_CARD     = {1.00, 1.00, 1.00, 0.84, 0.87, 0.91};
static const CouleurCarte COL_BAN_NORMAL   = {0.90, 0.96, 0.92, 0.51, 0.79, 0.58};
static const CouleurCarte COL_BAN_TENDU    = {1.00, 0.97, 0.88, 0.99, 0.84, 0.39};
static const CouleurCarte COL_BAN_CRITIQUE = {0.99, 0.91, 0.90, 0.95, 0.55, 0.51};
static const CouleurCarte COL_BOX_LIBRE    = {0.93, 0.97, 0.93, 0.30, 0.69, 0.31};
static const CouleurCarte COL_BOX_OCCUPE   = {0.99, 0.93, 0.92, 0.90, 0.22, 0.21};
static const CouleurCarte COL_PRIO_CARDS[NB_PRIORITES] = {
    {0.99, 0.91, 0.90, 0.90, 0.30, 0.27},
    {1.00, 0.94, 0.89, 0.92, 0.52, 0.14},
    {1.00, 0.97, 0.88, 0.88, 0.70, 0.18},
    {0.90, 0.96, 0.92, 0.25, 0.65, 0.35}
};

static const char *GROUPES_SANGUINS[] = {"O+", "O-", "A+", "A-", "B+", "B-", "AB+", "AB-"};
#define NB_GROUPES_SANGUINS 8

enum {
    TAB_DASHBOARD  = 0,
    TAB_PATIENTS   = 1,
    TAB_ADMISSIONS = 2,
    TAB_BOX        = 3,
    TAB_DOSSIERS   = 4
};

/* Structure qui garde les pointeurs vers tous nos widgets GTK pour pouvoir les rafraichir facilement */
typedef struct {
    SystemeUrgences *sys;
    GtkWidget *window;
    GtkWidget *notebook;
    GtkWidget *banner_box;
    GtkWidget *lbl_banner;
    GtkWidget *lbl_status;
    guint timer_id;

    /* Tableau de bord */
    GtkWidget *lbl_kpi_attente;
    GtkWidget *lbl_kpi_soins;
    GtkWidget *lbl_kpi_termines;
    GtkWidget *lbl_kpi_temps;
    GtkWidget *draw_saturation;
    float sat_val;
    int sat_alerte;
    GtkWidget *lbl_prio_counts[NB_PRIORITES];
    GtkWidget *lbl_next_patient;
    GtkWidget *btn_undo_dash;
    GtkWidget *chk_demo;

    /* Onglet Patients (ABR) */
    GtkListStore *store_patients;
    GtkTreeModelFilter *filter_patients;
    GtkWidget *tree_patients;
    GtkWidget *ent_p_search;
    GtkWidget *ent_p_nom, *ent_p_prenom, *spin_p_age, *ent_p_tel, *combo_p_sang, *ent_p_ant;

    /* Onglet Admissions & File */
    GtkListStore *store_adm_patients;
    GtkWidget *combo_adm_patient;
    GtkListStore *store_file;
    GtkWidget *tree_file;
    GtkWidget *combo_adm_prio;
    GtkWidget *ent_adm_motif;

    /* Onglet Prises en charge & Box */
    GtkWidget *btn_undo_box;
    GtkWidget *box_cards[MAX_BOXES];
    GtkWidget *box_labels[MAX_BOXES];
    GtkWidget *box_buttons[MAX_BOXES];

    /* Onglet Dossiers & Stats */
    GtkListStore *store_dossiers;
    GtkTreeModelFilter *filter_dossiers;
    GtkWidget *tree_dossiers;
    GtkWidget *combo_dos_filtre;
    GtkWidget *lbl_stats_detail;
} AppUI;

static void rafraichir_temps_reel(AppUI *ui);
static void rafraichir_tout(AppUI *ui);

/* Copie une chaine UTF-8 dans un buffer fixe en faisant gaffe a ne pas couper un accent en plein milieu */
static void copier_utf8_tronque(char *dst, const char *src, size_t dst_size) {
    if (dst == NULL || dst_size == 0) return;
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if (len < dst_size) {
        memcpy(dst, src, len + 1);
        return;
    }
    size_t max_bytes = dst_size - 1;
    memcpy(dst, src, max_bytes);
    dst[max_bytes] = '\0';
    const gchar *end = NULL;
    if (!g_utf8_validate(dst, -1, &end) && end != NULL) {
        dst[end - dst] = '\0';
    }
}

/* Transforme un nombre de secondes en texte lisible ("3 min 12 s" ou "1 h 05 min") */
static void formater_duree_sec(int sec, char *buf, size_t buf_size) {
    if (sec < 0) sec = 0;
    if (sec >= 3600) {
        snprintf(buf, buf_size, "%d h %02d min", sec / 3600, (sec % 3600) / 60);
    } else {
        snprintf(buf, buf_size, "%d min %02d s", sec / 60, sec % 60);
    }
}

/* Trace un chemin rectangle avec des coins arrondis dans Cairo */
static void tracer_rectangle_arrondi(cairo_t *cr, double x, double y, double w, double h, double r) {
    if (r > w / 2.0) r = w / 2.0;
    if (r > h / 2.0) r = h / 2.0;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r,     r, -M_PI / 2.0, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0.0,         M_PI / 2.0);
    cairo_arc(cr, x + r,     y + h - r, r, M_PI / 2.0,  M_PI);
    cairo_arc(cr, x + r,     y + r,     r, M_PI,        3.0 * M_PI / 2.0);
    cairo_close_path(cr);
}

/* Dessine le fond et la bordure de nos cartes/bandeaux en utilisant la couleur attachee au widget */
static gboolean on_draw_carte(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)data;
    const CouleurCarte *c = (const CouleurCarte *)g_object_get_data(G_OBJECT(w), "carte_couleur");
    if (c == NULL) {
        return FALSE;
    }
    double width = (double)gtk_widget_get_allocated_width(w);
    double height = (double)gtk_widget_get_allocated_height(w);
    int carre = (c == &COL_FOND_FENETRE || c == &COL_DIALOG_HDR || GTK_IS_WINDOW(w));

    if (!carre) {
        tracer_rectangle_arrondi(cr, 1.0, 1.0, width - 2.0, height - 2.0, 10.0);
        cairo_set_source_rgb(cr, c->r, c->g, c->b);
        cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, c->br, c->bg, c->bb);
        cairo_set_line_width(cr, 1.5);
        cairo_stroke(cr);
    } else {
        cairo_set_source_rgb(cr, c->r, c->g, c->b);
        cairo_rectangle(cr, 0.0, 0.0, width, height);
        cairo_fill(cr);
        if (c == &COL_DIALOG_BG) {
            cairo_set_source_rgb(cr, c->br, c->bg, c->bb);
            cairo_set_line_width(cr, 1.5);
            cairo_rectangle(cr, 0.75, 0.75, width - 1.5, height - 1.5);
            cairo_stroke(cr);
        }
    }
    return FALSE;
}

/* Jauge de saturation dessinee directement avec Cairo et Pango (100% C, sans CSS) */
static gboolean on_draw_saturation(GtkWidget *w, cairo_t *cr, gpointer data) {
    AppUI *ui = (AppUI *)data;
    double width = (double)gtk_widget_get_allocated_width(w);
    double height = (double)gtk_widget_get_allocated_height(w);
    if (width < 4.0 || height < 4.0) return FALSE;

    tracer_rectangle_arrondi(cr, 1.0, 1.0, width - 2.0, height - 2.0, 8.0);
    cairo_set_source_rgb(cr, 0.90, 0.92, 0.95);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.80, 0.84, 0.89);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    double ratio = (double)ui->sat_val / 100.0;
    if (ratio < 0.0) ratio = 0.0;
    if (ratio > 1.0) ratio = 1.0;
    double fill_w = (width - 4.0) * ratio;
    if (fill_w > 4.0) {
        if (ui->sat_alerte == 2) cairo_set_source_rgb(cr, 0.85, 0.19, 0.15);
        else if (ui->sat_alerte == 1) cairo_set_source_rgb(cr, 0.95, 0.60, 0.00);
        else cairo_set_source_rgb(cr, 0.12, 0.56, 0.24);
        tracer_rectangle_arrondi(cr, 2.0, 2.0, fill_w, height - 4.0, 7.0);
        cairo_fill(cr);
    }

    const char *etat_txt = (ui->sat_alerte == 2) ? "CRITIQUE" : (ui->sat_alerte == 1 ? "TENDU" : "NORMAL");
    char txt[64];
    snprintf(txt, sizeof(txt), "Indice de saturation : %.1f%% (%s)", ui->sat_val, etat_txt);

    PangoLayout *layout = gtk_widget_create_pango_layout(w, txt);
    PangoFontDescription *desc = pango_font_description_from_string("Sans Bold 10");
    pango_layout_set_font_description(layout, desc);
    int tw = 0, th = 0;
    pango_layout_get_pixel_size(layout, &tw, &th);
    cairo_set_source_rgb(cr, 0.11, 0.16, 0.29);
    cairo_move_to(cr, (width - (double)tw) / 2.0, (height - (double)th) / 2.0);
    pango_cairo_show_layout(cr, layout);
    pango_font_description_free(desc);
    g_object_unref(layout);
    return FALSE;
}

/* Associe une palette CouleurCarte a un GtkBox et demande a GTK de le redessiner */
static void definir_couleur_carte(GtkWidget *w, const CouleurCarte *col) {
    g_object_set_data(G_OBJECT(w), "carte_couleur", (gpointer)col);
    gtk_widget_queue_draw(w);
}

/* Ajoute des marges autour d'un widget (sur GTK 3 ca sert aussi a creer le vrai padding dans les cartes) */
static void definir_padding_widget(GtkWidget *w, int pad_h, int pad_v) {
    gtk_widget_set_margin_start(w, pad_h);
    gtk_widget_set_margin_end(w, pad_h);
    gtk_widget_set_margin_top(w, pad_v);
    gtk_widget_set_margin_bottom(w, pad_v);
}

/* Astuce : on met une GtkBox interieure avec des marges dans une GtkBox dessinee en Cairo, comme ca le texte respire */
static GtkWidget *creer_carte(const CouleurCarte *col, GtkOrientation orientation, int spacing, int pad_h, int pad_v, GtkWidget **contenu_out) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    definir_couleur_carte(outer, col);
    g_signal_connect(outer, "draw", G_CALLBACK(on_draw_carte), NULL);

    GtkWidget *inner = gtk_box_new(orientation, spacing);
    definir_padding_widget(inner, pad_h, pad_v);
    gtk_box_pack_start(GTK_BOX(outer), inner, TRUE, TRUE, 0);
    if (contenu_out != NULL) *contenu_out = inner;
    return outer;
}

static void definir_markup_fmt(GtkWidget *lbl, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
static void definir_markup_fmt(GtkWidget *lbl, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    gchar *markup = g_markup_vprintf_escaped(fmt, args);
    va_end(args);
    gtk_label_set_markup(GTK_LABEL(lbl), markup);
    g_free(markup);
}

/* Cree un bouton GTK classique avec un label colore en Pango Markup */
static GtkWidget *creer_bouton_colore(const char *texte, const char *couleur_hex) {
    GtkWidget *btn = gtk_button_new();
    GtkWidget *lbl = gtk_label_new(NULL);
    definir_markup_fmt(lbl, "<span weight='bold' foreground='%s'>%s</span>", couleur_hex, texte);
    definir_padding_widget(lbl, 6, 2);
    gtk_container_add(GTK_CONTAINER(btn), lbl);
    return btn;
}

static GtkWidget *ajouter_bouton_box(GtkWidget *box, const char *texte, const char *couleur_hex,
                                     GCallback cb, AppUI *ui, int pack_end) {
    GtkWidget *btn = creer_bouton_colore(texte, couleur_hex);
    g_signal_connect(btn, "clicked", cb, ui);
    if (pack_end) {
        gtk_box_pack_end(GTK_BOX(box), btn, FALSE, FALSE, 0);
    } else {
        gtk_box_pack_start(GTK_BOX(box), btn, FALSE, FALSE, 0);
    }
    return btn;
}

/* Met a jour le petit message d'etat tout en bas de la fenetre */
static void afficher_info(AppUI *ui, const char *msg) {
    definir_markup_fmt(ui->lbl_status, "<span foreground='#3c4043'>%s</span>", msg);
}

/* Ajoute un peu de marge interieure aux boutons standard des boites de dialogue GTK */
static void styler_bouton_reponse(GtkDialog *dlg, gint response_id) {
    GtkWidget *btn = gtk_dialog_get_widget_for_response(dlg, response_id);
    if (btn != NULL && GTK_IS_BIN(btn)) {
        GtkWidget *child = gtk_bin_get_child(GTK_BIN(btn));
        if (child != NULL) {
            definir_padding_widget(child, 10, 3);
        }
    }
}

/* Enleve la barre macOS transparente sur les popups et peint un fond + bordure solides */
static void preparer_fenetre_dialog(GtkWidget *dlg) {
    gtk_window_set_decorated(GTK_WINDOW(dlg), FALSE);
    gtk_window_set_position(GTK_WINDOW(dlg), GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_widget_set_app_paintable(dlg, TRUE);
    definir_couleur_carte(dlg, &COL_DIALOG_BG);
    g_signal_connect(dlg, "draw", G_CALLBACK(on_draw_carte), NULL);
}

/* Barre de titre opaque dessinee en Cairo pour remplacer la barre native transparente */
static GtkWidget *creer_barre_titre_dialog(const char *titre) {
    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_margin_start(hdr, 2);
    gtk_widget_set_margin_end(hdr, 2);
    gtk_widget_set_margin_top(hdr, 2);
    definir_couleur_carte(hdr, &COL_DIALOG_HDR);
    g_signal_connect(hdr, "draw", G_CALLBACK(on_draw_carte), NULL);

    GtkWidget *lbl = gtk_label_new(NULL);
    definir_markup_fmt(lbl, "<span weight='bold' foreground='#ffffff'>%s</span>", titre);
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    definir_padding_widget(lbl, 16, 10);
    gtk_box_pack_start(GTK_BOX(hdr), lbl, TRUE, TRUE, 0);
    return hdr;
}

static GtkWidget *creer_dialog_modal(AppUI *ui, const char *titre, int largeur) {
    GtkWidget *dlg = gtk_dialog_new();
    gtk_window_set_title(GTK_WINDOW(dlg), titre);
    gtk_window_set_transient_for(GTK_WINDOW(dlg), GTK_WINDOW(ui->window));
    gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(dlg), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dlg), largeur, -1);
    preparer_fenetre_dialog(dlg);

    GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_container_set_border_width(GTK_CONTAINER(area), 0);
    gtk_box_pack_start(GTK_BOX(area), creer_barre_titre_dialog(titre), FALSE, FALSE, 0);
    return dlg;
}

static gint executer_dialog_modal(GtkWidget *dlg) {
    g_signal_connect(dlg, "destroy", G_CALLBACK(gtk_widget_destroyed), &dlg);
    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    if (dlg != NULL) {
        gtk_widget_destroy(dlg);
    }
    return resp;
}

static gint executer_message_dialog(AppUI *ui, GtkMessageType type, GtkButtonsType buttons,
                                    const char *titre, const char *msg) {
    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(ui->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        type, buttons, "%s", titre
    );
    if (msg != NULL && msg[0]) {
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s", msg);
    }
    gtk_window_set_title(GTK_WINDOW(dlg), titre);
    preparer_fenetre_dialog(dlg);
    if (buttons == GTK_BUTTONS_OK) {
        styler_bouton_reponse(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    } else {
        styler_bouton_reponse(GTK_DIALOG(dlg), GTK_RESPONSE_YES);
        styler_bouton_reponse(GTK_DIALOG(dlg), GTK_RESPONSE_NO);
    }
    return executer_dialog_modal(dlg);
}

static void afficher_popup(AppUI *ui, GtkMessageType type, const char *titre, const char *msg) {
    executer_message_dialog(ui, type, GTK_BUTTONS_OK, titre, msg);
}

static void afficher_alerte(AppUI *ui, const char *titre, const char *msg) {
    afficher_popup(ui, GTK_MESSAGE_WARNING, titre, msg);
}

static int confirmer_action(AppUI *ui, const char *titre, const char *msg) {
    return executer_message_dialog(ui, GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO, titre, msg) == GTK_RESPONSE_YES;
}

typedef struct {
    const char *titre;
    int col;
    int sort;
} ColonneDef;

/* Ajoute une colonne texte dans un GtkTreeView avec un peu de marge et un tri optionnel */
static void ajouter_colonnes_table(GtkWidget *tree, const ColonneDef *cols, int nb) {
    int i;
    for (i = 0; i < nb; i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        g_object_set(r, "xpad", 8, "ypad", 5, NULL);
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(
            cols[i].titre, r, "text", cols[i].col, NULL);
        gtk_tree_view_column_set_resizable(col, TRUE);
        if (cols[i].sort >= 0) {
            gtk_tree_view_column_set_sort_column_id(col, cols[i].sort);
        }
        gtk_tree_view_append_column(GTK_TREE_VIEW(tree), col);
    }
}

static GtkWidget *creer_tree_filtre_trie(GtkListStore *store, GtkTreeModelFilter **filter_out,
                                         GtkTreeModelFilterVisibleFunc fn, AppUI *ui) {
    GtkTreeModelFilter *flt = GTK_TREE_MODEL_FILTER(gtk_tree_model_filter_new(GTK_TREE_MODEL(store), NULL));
    gtk_tree_model_filter_set_visible_func(flt, fn, ui, NULL);
    GtkTreeModel *sort_model = gtk_tree_model_sort_new_with_model(GTK_TREE_MODEL(flt));
    GtkWidget *tree = gtk_tree_view_new_with_model(sort_model);
    g_object_unref(sort_model);
    g_object_unref(flt);
    g_object_unref(store);
    *filter_out = flt;
    return tree;
}

static int selectionner_patient_combo_par_id(GtkComboBox *combo, int id_patient) {
    GtkTreeModel *model = gtk_combo_box_get_model(combo);
    GtkTreeIter it;
    if (!gtk_tree_model_get_iter_first(model, &it)) {
        return 0;
    }
    do {
        int id = 0;
        gtk_tree_model_get(model, &it, 0, &id, -1);
        if (id == id_patient) {
            gtk_combo_box_set_active_iter(combo, &it);
            return 1;
        }
    } while (gtk_tree_model_iter_next(model, &it));
    return 0;
}

static void selectionner_groupe_sanguin(GtkComboBoxText *combo, const char *sang) {
    int i;
    for (i = 0; i < NB_GROUPES_SANGUINS; i++) {
        if (sang != NULL && strcmp(GROUPES_SANGUINS[i], sang) == 0) {
            gtk_combo_box_set_active(GTK_COMBO_BOX(combo), i);
            return;
        }
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
}

static void reinitialiser_formulaire_patient(AppUI *ui) {
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_nom), "");
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_prenom), "");
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->spin_p_age), 30);
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_tel), "");
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui->combo_p_sang), 0);
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_ant), "");
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(ui->tree_patients));
    gtk_tree_selection_unselect_all(sel);
}

/* ==================== CALLBACKS DES TABLEAUX & FILTRES ==================== */

/* Appelee pendant le parcours infixe de l'ABR pour remplir le tableau des patients dans l'ordre des ID */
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

/* Remplit la liste deroulante de l'onglet Admissions depuis l'ABR */
static void cb_remplir_combo_patient(const Patient *p, void *user_data) {
    GtkListStore *store = GTK_LIST_STORE(user_data);
    char label[160];
    snprintf(label, sizeof(label), "#%d - %s %s (%s, %d ans)",
             p->id, p->nom, p->prenom, p->groupe_sanguin, p->age);
    GtkTreeIter it;
    gtk_list_store_append(store, &it);
    gtk_list_store_set(store, &it, 0, p->id, 1, label, -1);
}

static gboolean contient_insensible(const char *haystack, const char *needle_fold) {
    if (needle_fold == NULL || !needle_fold[0]) return TRUE;
    if (haystack == NULL || !haystack[0]) return FALSE;
    gchar *h_fold = g_utf8_casefold(haystack, -1);
    gboolean found = (strstr(h_fold, needle_fold) != NULL);
    g_free(h_fold);
    return found;
}

/* Filtre dynamique pour la barre de recherche de l'onglet Patients */
static gboolean cb_filtrer_patient(GtkTreeModel *model, GtkTreeIter *iter, gpointer data) {
    AppUI *ui = (AppUI *)data;
    const char *query = gtk_entry_get_text(GTK_ENTRY(ui->ent_p_search));
    if (query == NULL || !query[0]) {
        return TRUE;
    }

    int id = 0;
    gchar *nom = NULL, *prenom = NULL, *sang = NULL, *tel = NULL;
    gtk_tree_model_get(model, iter, 0, &id, 1, &nom, 2, &prenom, 4, &sang, 5, &tel, -1);

    gchar *q_fold = g_utf8_casefold(query, -1);
    char id_buf[24];
    snprintf(id_buf, sizeof(id_buf), "%d", id);

    gboolean match = (strstr(id_buf, q_fold) != NULL) ||
                     contient_insensible(nom, q_fold) ||
                     contient_insensible(prenom, q_fold) ||
                     contient_insensible(sang, q_fold) ||
                     contient_insensible(tel, q_fold);

    g_free(q_fold);
    g_free(nom);
    g_free(prenom);
    g_free(sang);
    g_free(tel);
    return match;
}

/* Filtre de l'onglet Dossiers (Tous / En cours / Termines) */
static gboolean cb_filtrer_dossier(GtkTreeModel *model, GtkTreeIter *iter, gpointer data) {
    AppUI *ui = (AppUI *)data;
    int filtre = gtk_combo_box_get_active(GTK_COMBO_BOX(ui->combo_dos_filtre));
    if (filtre <= 0) {
        return TRUE; /* Tous */
    }
    gchar *statut = NULL;
    gtk_tree_model_get(model, iter, 7, &statut, -1);
    gboolean ok = FALSE;
    if (statut != NULL) {
        if (filtre == 1) ok = (strcmp(statut, "En cours") == 0);
        else if (filtre == 2) ok = (strcmp(statut, "Termine") == 0);
        g_free(statut);
    }
    return ok;
}

/* ==================== RAFRAICHISSEMENT UI ==================== */

/* Active/desactive le bouton Annuler et met a jour son infobulle selon le sommet de la pile */
static void maj_bouton_undo(GtkWidget *btn, const PileActions *pile) {
    if (btn == NULL) return;
    int actif = (pile->taille > 0 && pile->sommet != NULL);
    gtk_widget_set_sensitive(btn, actif);
    if (!actif) {
        gtk_widget_set_tooltip_text(btn, "Aucune action reversible dans la pile.");
        return;
    }
    const ActionUndo *top = &pile->sommet->action;
    char tip[160];
    if (top->type == ACTION_ADMISSION) {
        snprintf(tip, sizeof(tip), "Annuler : Admission #%d (Patient ID %d)",
                 top->admission.id_admission, top->admission.id_patient);
    } else {
        snprintf(tip, sizeof(tip), "Annuler : Prise en charge dossier #%d (Box %d)",
                 top->id_dossier, top->id_box);
    }
    gtk_widget_set_tooltip_text(btn, tip);
}

/*
 * Met a jour tout ce qui bouge en temps reel (toutes les 5s ou apres une action) :
 * bandeau, KPIs, jauge Cairo, file d'attente et etat des 6 box.
 * On ne touche PAS a store_patients ici sinon ca perd la selection pendant qu'on tape !
 */
static void rafraichir_temps_reel(AppUI *ui) {
    SystemeUrgences *sys = ui->sys;
    Statistiques st = calculer_statistiques(sys);
    int alerte = 0;
    float sat = calculer_saturation(sys->files, sys->boxes, MAX_BOXES, &alerte);

    /* 1. Bandeau de saturation (Cairo + Pango Markup) */
    const char *etat_txt = (alerte == 2) ? "CRITIQUE" : (alerte == 1 ? "TENDU" : "NORMAL");
    const char *fg_hex   = (alerte == 2) ? "#c5221f"  : (alerte == 1 ? "#b06000" : "#137333");
    const CouleurCarte *ban_col = (alerte == 2) ? &COL_BAN_CRITIQUE : (alerte == 1 ? &COL_BAN_TENDU : &COL_BAN_NORMAL);

    definir_couleur_carte(ui->banner_box, ban_col);
    definir_markup_fmt(ui->lbl_banner,
        "<span weight='bold' foreground='%s'>Etat du service : %s  |  Saturation : %.1f%%  |  File : %d  |  Box occupes : %d/%d  |  Actions Undo : %d</span>",
        fg_hex, etat_txt, sat, st.en_attente_total,
        compter_boxes_occupes(sys->boxes, MAX_BOXES), MAX_BOXES, sys->pile_undo.taille);

    /* 2. KPIs & Barre de saturation Tableau de bord */
    definir_markup_fmt(ui->lbl_kpi_attente, "<span size='xx-large' weight='bold' foreground='#1b2a4a'>%d</span>", st.en_attente_total);
    definir_markup_fmt(ui->lbl_kpi_soins, "<span size='xx-large' weight='bold' foreground='#1b2a4a'>%d / %d</span>", st.en_cours, MAX_BOXES);
    definir_markup_fmt(ui->lbl_kpi_termines, "<span size='xx-large' weight='bold' foreground='#137333'>%d</span>", st.termines);
    definir_markup_fmt(ui->lbl_kpi_temps, "<span size='xx-large' weight='bold' foreground='#1a73e8'>%.1f min</span>", st.temps_attente_moyen_min);

    ui->sat_val = sat;
    ui->sat_alerte = alerte;
    gtk_widget_queue_draw(ui->draw_saturation);

    const char *prio_hex[NB_PRIORITES] = {"#c5221f", "#d97706", "#9a6700", "#137333"};
    const char *prio_code[NB_PRIORITES] = {"P1 Critique", "P2 Urgent", "P3 Modere", "P4 Mineur"};
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        definir_markup_fmt(ui->lbl_prio_counts[i],
            "<span weight='bold' foreground='%s'>%s : %d</span>",
            prio_hex[i], prio_code[i], st.en_attente_par_prio[i]);
    }

    /* Apercu du prochain patient appelable */
    Admission next_adm;
    int next_box_idx = -1;
    int disp = consulter_prochain_dispatchable(sys, &next_adm, &next_box_idx);
    if (disp == 1) {
        NoeudPatient *np = rechercher_patient(sys->patients, next_adm.id_patient);
        definir_markup_fmt(ui->lbl_next_patient,
            "<span foreground='#1b2a4a'><b>Prochain appel :</b></span> <span weight='bold' foreground='#1a73e8'>%s %s</span> <span foreground='#1b2a4a'>(ID #%d)  |  "
            "<b>%s</b>  |  Motif : %s  →  </span><span weight='bold' foreground='#137333'>%s</span>",
            np ? np->data.nom : "Patient", np ? np->data.prenom : "", next_adm.id_patient,
            priorite_label(next_adm.priorite), next_adm.motif, sys->boxes[next_box_idx].nom);
    } else if (disp == -1) {
        consulter_prochain_patient(sys->files, &next_adm);
        definir_markup_fmt(ui->lbl_next_patient,
            "<span weight='bold' foreground='#c5221f'>%d patient(s) en attente</span> — "
            "aucun box compatible libre pour la priorite en file (%s).",
            st.en_attente_total, priorite_label(next_adm.priorite));
    } else {
        definir_markup_fmt(ui->lbl_next_patient, "<span foreground='#5f6368'>Aucun patient en file d'attente pour le moment.</span>");
    }

    maj_bouton_undo(ui->btn_undo_dash, &sys->pile_undo);
    maj_bouton_undo(ui->btn_undo_box, &sys->pile_undo);

    /* 3. File d'attente (de P1 a P4) avec couleur de ligne + on garde la selection si elle existe */
    int sel_adm_id = -1;
    GtkTreeSelection *sel_file = gtk_tree_view_get_selection(GTK_TREE_VIEW(ui->tree_file));
    GtkTreeModel *m_file = NULL;
    GtkTreeIter it_file;
    if (gtk_tree_selection_get_selected(sel_file, &m_file, &it_file)) {
        gtk_tree_model_get(m_file, &it_file, 0, &sel_adm_id, -1);
    }

    gtk_list_store_clear(ui->store_file);
    time_t now = time(NULL);
    const char *couleurs[NB_PRIORITES] = {"#fce8e6", "#fef0e6", "#fef7e0", "#e6f4ea"};
    for (i = 0; i < NB_PRIORITES; i++) {
        NoeudFile *cur = sys->files[i].tete;
        while (cur != NULL) {
            NoeudPatient *np = rechercher_patient(sys->patients, cur->data.id_patient);
            char nom_complet[110];
            if (np) snprintf(nom_complet, sizeof(nom_complet), "%s %s", np->data.nom, np->data.prenom);
            else snprintf(nom_complet, sizeof(nom_complet), "Patient #%d", cur->data.id_patient);

            char att[48];
            formater_duree_sec((int)difftime(now, cur->data.heure_arrivee), att, sizeof(att));
            if (cur->data.escalade) {
                strncat(att, " [ESC]", sizeof(att) - strlen(att) - 1);
            }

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
                7, "#1b2a4a",
                -1);
            if (cur->data.id_admission == sel_adm_id) {
                gtk_tree_selection_select_iter(sel_file, &it);
            }
            cur = cur->suivant;
        }
    }

    /* 4. Les 6 cartes des box de soins (vert si libre, rouge avec infos si occupe) */
    for (i = 0; i < MAX_BOXES; i++) {
        BoxSoins *b = &sys->boxes[i];
        definir_couleur_carte(ui->box_cards[i], b->occupe ? &COL_BOX_OCCUPE : &COL_BOX_LIBRE);

        if (b->occupe) {
            NoeudPatient *np = rechercher_patient(sys->patients, b->id_patient);
            NoeudDossier *nd = trouver_dossier(sys->dossiers, b->id_dossier);
            char duree_soin[32] = "0 min 00 s";
            if (nd != NULL) {
                formater_duree_sec((int)difftime(now, nd->data.heure_debut_soin), duree_soin, sizeof(duree_soin));
            }
            definir_markup_fmt(ui->box_labels[i],
                "<span foreground='#1b2a4a'><b>%s</b></span>\n"
                "<span size='small' foreground='#5f6368'>[%s]</span>\n"
                "<span weight='bold' foreground='#c5221f'>OCCUPE — Dossier #%d (%s)</span>\n"
                "<span foreground='#1b2a4a'><b>Patient :</b> %s %s</span>\n"
                "<span size='small' foreground='#3c4043'>Motif : %s</span>\n"
                "<span size='small' foreground='#1a73e8'>En soin depuis : %s</span>",
                b->nom, type_box_label(b->type), b->id_dossier,
                nd ? priorite_label(nd->data.priorite) : "?",
                np ? np->data.nom : "?", np ? np->data.prenom : "",
                nd ? nd->data.motif : "-",
                duree_soin);
        } else {
            definir_markup_fmt(ui->box_labels[i],
                "<span foreground='#1b2a4a'><b>%s</b></span>\n"
                "<span size='small' foreground='#5f6368'>[%s]</span>\n"
                "<span weight='bold' foreground='#137333'>LIBRE</span>",
                b->nom, type_box_label(b->type));
        }
        gtk_widget_set_sensitive(ui->box_buttons[i], b->occupe);
    }

    definir_markup_fmt(ui->lbl_stats_detail,
        "<span foreground='#1b2a4a'><b>Total patients (ABR) :</b> %d   |   <b>En attente :</b> P1: %d, P2: %d, P3: %d, P4: %d   |   <b>En cours :</b> %d   |   <b>Termines :</b> %d</span>",
        st.total_patients, st.en_attente_par_prio[0], st.en_attente_par_prio[1],
        st.en_attente_par_prio[2], st.en_attente_par_prio[3], st.en_cours, st.termines);
}

/* Rafraichit tout l'ecran, y compris l'ABR des patients, le combo d'admission et les dossiers */
static void rafraichir_tout(AppUI *ui) {
    SystemeUrgences *sys = ui->sys;
    rafraichir_temps_reel(ui);

    /* Recharge le tableau des patients via un parcours infixe -> trie par ID */
    gtk_list_store_clear(ui->store_patients);
    parcours_infixe_patients(sys->patients, cb_remplir_patient, ui->store_patients);
    gtk_tree_model_filter_refilter(ui->filter_patients);

    /* Combo selecteur patient dans Admissions (preserve la selection active) */
    int pid_actif = -1;
    GtkTreeIter it_c;
    if (gtk_combo_box_get_active_iter(GTK_COMBO_BOX(ui->combo_adm_patient), &it_c)) {
        gtk_tree_model_get(GTK_TREE_MODEL(ui->store_adm_patients), &it_c, 0, &pid_actif, -1);
    }
    gtk_list_store_clear(ui->store_adm_patients);
    parcours_infixe_patients(sys->patients, cb_remplir_combo_patient, ui->store_adm_patients);
    if (pid_actif < 0 || !selectionner_patient_combo_par_id(GTK_COMBO_BOX(ui->combo_adm_patient), pid_actif)) {
        if (gtk_tree_model_iter_n_children(GTK_TREE_MODEL(ui->store_adm_patients), NULL) > 0) {
            gtk_combo_box_set_active(GTK_COMBO_BOX(ui->combo_adm_patient), 0);
        }
    }

    /* Dossiers medicaux */
    gtk_list_store_clear(ui->store_dossiers);
    NoeudDossier *nd = sys->dossiers;
    while (nd != NULL) {
        NoeudPatient *np = rechercher_patient(sys->patients, nd->data.id_patient);
        char nom_c[110];
        if (np) snprintf(nom_c, sizeof(nom_c), "%s %s", np->data.nom, np->data.prenom);
        else snprintf(nom_c, sizeof(nom_c), "ID #%d", nd->data.id_patient);

        char att_buf[32], soin_buf[32];
        formater_duree_sec((int)difftime(nd->data.heure_debut_soin, nd->data.heure_arrivee), att_buf, sizeof(att_buf));
        if (nd->data.statut == STATUT_TERMINE && nd->data.heure_fin_soin >= nd->data.heure_debut_soin) {
            formater_duree_sec((int)difftime(nd->data.heure_fin_soin, nd->data.heure_debut_soin), soin_buf, sizeof(soin_buf));
        } else {
            strcpy(soin_buf, "En cours");
        }

        GtkTreeIter it;
        gtk_list_store_append(ui->store_dossiers, &it);
        gtk_list_store_set(ui->store_dossiers, &it,
            0, nd->data.id_dossier,
            1, nom_c,
            2, priorite_label(nd->data.priorite),
            3, nd->data.id_box,
            4, nd->data.motif,
            5, att_buf,
            6, soin_buf,
            7, nd->data.statut == STATUT_TERMINE ? "Termine" : "En cours",
            8, nd->data.medecin,
            9, nd->data.diagnostic,
            10, nd->data.prescription[0] ? nd->data.prescription : "-",
            11, orientation_label(nd->data.orientation),
            -1);
        nd = nd->suivant;
    }
    gtk_tree_model_filter_refilter(ui->filter_dossiers);
}

/* ==================== CALLBACKS DES BOUTONS & SIGNAUX ==================== */

/* Quand on clique sur un patient dans le tableau, on pre-remplit le formulaire */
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
    selectionner_groupe_sanguin(GTK_COMBO_BOX_TEXT(ui->combo_p_sang), np->data.groupe_sanguin);
    gtk_entry_set_text(GTK_ENTRY(ui->ent_p_ant), np->data.antecedents);

    selectionner_patient_combo_par_id(GTK_COMBO_BOX(ui->combo_adm_patient), id);
}

static void on_search_patient_changed(GtkSearchEntry *entry, gpointer data) {
    (void)entry;
    AppUI *ui = (AppUI *)data;
    gtk_tree_model_filter_refilter(ui->filter_patients);
}

static void on_effacer_form_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    reinitialiser_formulaire_patient(ui);
    gtk_widget_grab_focus(ui->ent_p_nom);
}

/* Helpers de selection et de lecture du formulaire Patient pour eviter les doublons */
static int obtenir_selection_tree(AppUI *ui, GtkWidget *tree, int *id_out,
                                  const char *msg_vide, GtkTreeModel **model_out, GtkTreeIter *iter_out) {
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(tree));
    GtkTreeModel *model = NULL;
    GtkTreeIter it;
    if (!gtk_tree_selection_get_selected(sel, &model, &it)) {
        afficher_alerte(ui, "Selection", msg_vide);
        return 0;
    }
    gtk_tree_model_get(model, &it, 0, id_out, -1);
    if (model_out != NULL) *model_out = model;
    if (iter_out != NULL) *iter_out = it;
    return 1;
}

static void selectionner_patient_tree_par_id(GtkWidget *tree, int id_patient) {
    GtkTreeModel *model = gtk_tree_view_get_model(GTK_TREE_VIEW(tree));
    GtkTreeIter it;
    if (model == NULL || !gtk_tree_model_get_iter_first(model, &it)) {
        return;
    }
    do {
        int id = 0;
        gtk_tree_model_get(model, &it, 0, &id, -1);
        if (id == id_patient) {
            gtk_tree_selection_select_iter(gtk_tree_view_get_selection(GTK_TREE_VIEW(tree)), &it);
            return;
        }
    } while (gtk_tree_model_iter_next(model, &it));
}

static int lire_formulaire_patient(AppUI *ui, Patient *p, int id_patient) {
    const char *nom = gtk_entry_get_text(GTK_ENTRY(ui->ent_p_nom));
    const char *prenom = gtk_entry_get_text(GTK_ENTRY(ui->ent_p_prenom));
    if (!nom[0] || !prenom[0]) {
        afficher_alerte(ui, "Validation", "Le nom et le prenom sont obligatoires.");
        return 0;
    }
    gchar *sang = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(ui->combo_p_sang));
    memset(p, 0, sizeof(Patient));
    p->id = id_patient;
    copier_utf8_tronque(p->nom, nom, MAX_NOM);
    copier_utf8_tronque(p->prenom, prenom, MAX_NOM);
    p->age = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(ui->spin_p_age));
    copier_utf8_tronque(p->telephone, gtk_entry_get_text(GTK_ENTRY(ui->ent_p_tel)), MAX_TEL);
    copier_utf8_tronque(p->groupe_sanguin, sang ? sang : "O+", MAX_SANG);
    copier_utf8_tronque(p->antecedents, gtk_entry_get_text(GTK_ENTRY(ui->ent_p_ant)), MAX_TEXTE);
    g_free(sang);
    return 1;
}

/* Saute directement vers l'onglet Admissions avec le patient selectionne deja pret */
static void on_aller_admettre_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    int id = 0;
    if (!obtenir_selection_tree(ui, ui->tree_patients, &id, "Selectionnez d'abord un patient a admettre.", NULL, NULL)) {
        return;
    }
    selectionner_patient_combo_par_id(GTK_COMBO_BOX(ui->combo_adm_patient), id);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(ui->notebook), TAB_ADMISSIONS);
    gtk_widget_grab_focus(ui->ent_adm_motif);
}

/* Recupere les champs du formulaire, cree un patient et l'insere dans l'ABR */
static void on_ajouter_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    Patient p;
    if (!lire_formulaire_patient(ui, &p, ui->sys->prochain_id_patient)) {
        return;
    }
    ui->sys->prochain_id_patient++;
    ui->sys->patients = inserer_patient(ui->sys->patients, p);
    reinitialiser_formulaire_patient(ui);

    char msg[120];
    snprintf(msg, sizeof(msg), "Patient #%d (%s %s) ajoute dans l'ABR.", p.id, p.nom, p.prenom);
    afficher_info(ui, msg);
    rafraichir_tout(ui);
    selectionner_patient_combo_par_id(GTK_COMBO_BOX(ui->combo_adm_patient), p.id);
}

/* Met a jour dans l'ABR le patient actuellement selectionne dans la table */
static void on_modifier_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    int id = 0;
    if (!obtenir_selection_tree(ui, ui->tree_patients, &id, "Selectionnez d'abord un patient a modifier.", NULL, NULL)) {
        return;
    }
    Patient p;
    if (!lire_formulaire_patient(ui, &p, id)) {
        return;
    }
    if (modifier_patient(ui->sys->patients, p)) {
        afficher_info(ui, "Fiche patient mise a jour dans l'ABR.");
        rafraichir_tout(ui);
        selectionner_patient_tree_par_id(ui->tree_patients, p.id);
    }
}

/* Supprime un patient de l'ABR seulement s'il n'est ni en attente ni dans un box */
static void on_supprimer_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    int id = 0;
    GtkTreeModel *model = NULL;
    GtkTreeIter it;
    if (!obtenir_selection_tree(ui, ui->tree_patients, &id, "Selectionnez d'abord un patient dans la liste.", &model, &it)) {
        return;
    }
    gchar *nom = NULL, *prenom = NULL;
    gtk_tree_model_get(model, &it, 1, &nom, 2, &prenom, -1);

    if (patient_est_en_attente(ui->sys->files, id) || patient_est_en_soin(ui->sys->dossiers, id)) {
        g_free(nom);
        g_free(prenom);
        afficher_alerte(ui, "Suppression refusee", "Ce patient est actuellement en attente ou en cours de soin.");
        return;
    }

    char question[180];
    snprintf(question, sizeof(question), "Supprimer definitivement le patient #%d (%s %s) ?",
             id, nom ? nom : "", prenom ? prenom : "");
    g_free(nom);
    g_free(prenom);

    if (!confirmer_action(ui, "Confirmation de suppression", question)) {
        return;
    }

    int sup = 0;
    ui->sys->patients = supprimer_patient(ui->sys->patients, id, &sup);
    if (sup) {
        reinitialiser_formulaire_patient(ui);
        afficher_info(ui, "Patient supprime de l'ABR.");
        rafraichir_tout(ui);
    }
}

/* Cree une nouvelle admission et l'enfile dans la file de sa priorite (+ empile pour Undo) */
static void on_admettre_patient(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    GtkTreeIter it_c;
    if (!gtk_combo_box_get_active_iter(GTK_COMBO_BOX(ui->combo_adm_patient), &it_c)) {
        afficher_alerte(ui, "Patient requis", "Aucun patient disponible. Enregistrez un patient d'abord.");
        return;
    }
    int pid = 0;
    gtk_tree_model_get(GTK_TREE_MODEL(ui->store_adm_patients), &it_c, 0, &pid, -1);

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

    int prio_idx = gtk_combo_box_get_active(GTK_COMBO_BOX(ui->combo_adm_prio));
    if (prio_idx < 0 || prio_idx >= NB_PRIORITES) {
        afficher_alerte(ui, "Validation", "Veuillez selectionner une priorite valide.");
        return;
    }

    Admission adm;
    memset(&adm, 0, sizeof(Admission));
    adm.id_admission = ui->sys->prochain_id_admission;
    adm.id_patient = pid;
    copier_utf8_tronque(adm.motif, motif, MAX_TEXTE);
    adm.priorite = (Priorite)(prio_idx + 1);
    adm.heure_arrivee = time(NULL);
    adm.heure_niveau = adm.heure_arrivee;
    adm.statut = STATUT_EN_ATTENTE;
    adm.escalade = 0;

    if (!enfiler_admission(ui->sys->files, adm)) {
        afficher_popup(ui, GTK_MESSAGE_ERROR, "Erreur", "Impossible d'ajouter l'admission dans la file.");
        return;
    }
    ui->sys->prochain_id_admission++;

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

/* Remonte manuellement d'un niveau la ligne selectionnee dans la file d'attente */
static void on_escalader_selection(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    int id_adm = 0;
    if (!obtenir_selection_tree(ui, ui->tree_file, &id_adm, "Selectionnez une admission dans la file d'attente.", NULL, NULL)) {
        return;
    }
    if (escalader_admission_par_id(ui->sys->files, id_adm, time(NULL))) {
        char msg[120];
        snprintf(msg, sizeof(msg), "Admission #%d escaladee manuellement vers la priorite superieure.", id_adm);
        afficher_info(ui, msg);
        rafraichir_temps_reel(ui);
    } else {
        afficher_alerte(ui, "Priorite maximale", "Cette admission est deja en priorite P1 - Critique.");
    }
}

/* Retire une admission selectionnee dans la file d'attente apres confirmation */
static void on_retirer_selection(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    int id_adm = 0;
    GtkTreeModel *model = NULL;
    GtkTreeIter it;
    if (!obtenir_selection_tree(ui, ui->tree_file, &id_adm, "Selectionnez une admission a retirer de la file.", &model, &it)) {
        return;
    }
    gchar *nom = NULL;
    gtk_tree_model_get(model, &it, 3, &nom, -1);

    char question[160];
    snprintf(question, sizeof(question), "Retirer l'admission #%d (%s) de la file d'attente ?",
             id_adm, nom ? nom : "");
    g_free(nom);
    if (!confirmer_action(ui, "Retrait de la file", question)) {
        return;
    }

    if (retirer_admission_par_id(ui->sys->files, id_adm)) {
        char msg[120];
        snprintf(msg, sizeof(msg), "Admission #%d retiree de la file d'attente.", id_adm);
        afficher_info(ui, msg);
        rafraichir_temps_reel(ui);
    }
}

/* Appelle le patient le plus prioritaire ayant un box libre et lance sa prise en charge */
static void on_appeler_suivant(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    int id_d = 0, id_b = 0;
    int res = demarrer_prise_en_charge(ui->sys, &id_d, &id_b);
    if (res == 0) {
        afficher_popup(ui, GTK_MESSAGE_INFO, "File vide", "Aucun patient en attente dans les files.");
    } else if (res == -1) {
        afficher_alerte(ui, "Box indisponible", "Aucun box libre compatible avec la priorite des patients en attente.");
    } else {
        char msg[120];
        snprintf(msg, sizeof(msg), "Dossier #%d ouvert -> Patient affecte au Box %d.", id_d, id_b);
        afficher_info(ui, msg);
        rafraichir_tout(ui);
    }
}

static void ajouter_champ_grille(GtkWidget *grid, int row, const char *label_txt, GtkWidget *champ) {
    GtkWidget *lbl = gtk_label_new(label_txt);
    gtk_widget_set_halign(lbl, GTK_ALIGN_END);
    gtk_widget_set_hexpand(champ, TRUE);
    gtk_grid_attach(GTK_GRID(grid), lbl, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), champ, 1, row, 1, 1);
}

static void formater_horodatage(time_t t, char *buf, size_t sz, const char *defaut) {
    if (t > 0) {
        struct tm *tm_info = localtime(&t);
        if (tm_info != NULL) {
            strftime(buf, sz, "%d/%m/%Y %H:%M:%S", tm_info);
            return;
        }
    }
    snprintf(buf, sz, "%s", defaut);
}

/* Ouvre une fenetre propre pour saisir le medecin + diagnostic et fermer le soin du box */
static void on_terminer_box(GtkWidget *w, gpointer data) {
    AppUI *ui = (AppUI *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "box_idx"));
    BoxSoins *b = &ui->sys->boxes[idx];
    if (!b->occupe) return;

    NoeudDossier *nd = trouver_dossier(ui->sys->dossiers, b->id_dossier);
    NoeudPatient *np = rechercher_patient(ui->sys->patients, b->id_patient);

    GtkWidget *dlg = creer_dialog_modal(ui, "Cloturer la prise en charge", 480);

    GtkWidget *btn_cancel = creer_bouton_colore("Annuler", "#5f6368");
    GtkWidget *btn_ok = creer_bouton_colore("Terminer le soin", "#137333");
    gtk_widget_set_margin_bottom(btn_cancel, 12);
    gtk_widget_set_margin_bottom(btn_ok, 12);
    gtk_widget_set_margin_end(btn_ok, 14);
    gtk_dialog_add_action_widget(GTK_DIALOG(dlg), btn_cancel, GTK_RESPONSE_CANCEL);
    gtk_dialog_add_action_widget(GTK_DIALOG(dlg), btn_ok, GTK_RESPONSE_ACCEPT);
    gtk_widget_set_can_default(btn_ok, TRUE);

    GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    definir_padding_widget(vbox, 16, 14);

    /* Petit resume du patient/box (avec ses antecedents) pour eviter toute erreur avant la cloture */
    GtkWidget *resume_inner = NULL;
    GtkWidget *resume_card = creer_carte(&COL_KPI_CARD, GTK_ORIENTATION_VERTICAL, 4, 14, 10, &resume_inner);
    GtkWidget *lbl_resume = gtk_label_new(NULL);
    gtk_widget_set_halign(lbl_resume, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(lbl_resume), TRUE);
    definir_markup_fmt(lbl_resume,
        "<span foreground='#1b2a4a'><b>%s</b> — Dossier #%d (%s)</span>\n"
        "<span foreground='#3c4043'>Patient : <b>%s %s</b>   |   Motif : %s</span>\n"
        "<span size='small' foreground='#b06000'>Antecedents / Allergies : %s</span>",
        b->nom, b->id_dossier, nd ? priorite_label(nd->data.priorite) : "?",
        np ? np->data.nom : "Inconnu", np ? np->data.prenom : "",
        nd ? nd->data.motif : "-",
        (np && np->data.antecedents[0]) ? np->data.antecedents : "Aucun");
    gtk_box_pack_start(GTK_BOX(resume_inner), lbl_resume, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), resume_card, FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);

    GtkWidget *ent_med = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(ent_med), MAX_NOM - 1);
    gtk_entry_set_text(GTK_ENTRY(ent_med), "Dr. Ben Salem");
    gtk_entry_set_activates_default(GTK_ENTRY(ent_med), TRUE);

    GtkWidget *ent_diag = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(ent_diag), MAX_TEXTE - 1);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ent_diag), "Diagnostic medical...");
    gtk_entry_set_activates_default(GTK_ENTRY(ent_diag), TRUE);

    GtkWidget *ent_presc = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(ent_presc), MAX_TEXTE - 1);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ent_presc), "Medicaments, posologie, soins ou consignes...");
    gtk_entry_set_activates_default(GTK_ENTRY(ent_presc), TRUE);

    GtkWidget *combo_sortie = gtk_combo_box_text_new();
    int s;
    for (s = 1; s <= NB_ORIENTATIONS; s++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo_sortie), orientation_label((OrientationSortie)s));
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo_sortie), 0);

    ajouter_champ_grille(grid, 0, "Medecin :", ent_med);
    ajouter_champ_grille(grid, 1, "Diagnostic :", ent_diag);
    ajouter_champ_grille(grid, 2, "Prescription :", ent_presc);
    ajouter_champ_grille(grid, 3, "Mode de sortie :", combo_sortie);
    gtk_box_pack_start(GTK_BOX(vbox), grid, FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(area), vbox);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_widget_show_all(dlg);
    gtk_widget_grab_focus(ent_diag);

    if (executer_dialog_modal(dlg) == GTK_RESPONSE_ACCEPT) {
        char med_buf[MAX_NOM];
        char diag_buf[MAX_TEXTE];
        char presc_buf[MAX_TEXTE];
        copier_utf8_tronque(med_buf, gtk_entry_get_text(GTK_ENTRY(ent_med)), sizeof(med_buf));
        copier_utf8_tronque(diag_buf, gtk_entry_get_text(GTK_ENTRY(ent_diag)), sizeof(diag_buf));
        copier_utf8_tronque(presc_buf, gtk_entry_get_text(GTK_ENTRY(ent_presc)), sizeof(presc_buf));

        int sortie_idx = gtk_combo_box_get_active(GTK_COMBO_BOX(combo_sortie));
        OrientationSortie orient = (sortie_idx >= 0 && sortie_idx < NB_ORIENTATIONS)
                                   ? (OrientationSortie)(sortie_idx + 1)
                                   : SORTIE_DOMICILE;
        if (terminer_prise_en_charge(ui->sys, b->id_dossier, med_buf, diag_buf, presc_buf, orient)) {
            afficher_info(ui, "Soin cloture et box libere.");
            rafraichir_tout(ui);
        }
    }
}

static void ajouter_ligne_detail(GtkWidget *grid, int row, const char *cle, const char *val) {
    GtkWidget *lbl_k = gtk_label_new(NULL);
    definir_markup_fmt(lbl_k, "<span weight='bold' foreground='#5f6368'>%s</span>", cle);
    gtk_widget_set_halign(lbl_k, GTK_ALIGN_END);
    gtk_widget_set_valign(lbl_k, GTK_ALIGN_START);

    GtkWidget *lbl_v = gtk_label_new(NULL);
    definir_markup_fmt(lbl_v, "<span foreground='#1b2a4a'>%s</span>", val ? val : "-");
    gtk_widget_set_halign(lbl_v, GTK_ALIGN_START);
    gtk_widget_set_hexpand(lbl_v, TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(lbl_v), TRUE);
    gtk_label_set_selectable(GTK_LABEL(lbl_v), TRUE);

    gtk_grid_attach(GTK_GRID(grid), lbl_k, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), lbl_v, 1, row, 1, 1);
}

/* Affiche tous les details du dossier (horaires, motif, antecedents) dans une vraie fenetre formatee */
static void on_dossier_double_clic(GtkTreeView *tree, GtkTreePath *path, GtkTreeViewColumn *col, gpointer data) {
    (void)col;
    AppUI *ui = (AppUI *)data;
    GtkTreeModel *model = gtk_tree_view_get_model(tree);
    GtkTreeIter it;
    if (!gtk_tree_model_get_iter(model, &it, path)) return;

    int id_dossier = 0;
    gtk_tree_model_get(model, &it, 0, &id_dossier, -1);
    NoeudDossier *nd = trouver_dossier(ui->sys->dossiers, id_dossier);
    if (nd == NULL) return;

    NoeudPatient *np = rechercher_patient(ui->sys->patients, nd->data.id_patient);
    char t_arr[32], t_deb[32], t_fin[32];
    formater_horodatage(nd->data.heure_arrivee, t_arr, sizeof(t_arr), "-");
    formater_horodatage(nd->data.heure_debut_soin, t_deb, sizeof(t_deb), "-");
    formater_horodatage(nd->data.statut == STATUT_TERMINE ? nd->data.heure_fin_soin : 0,
                        t_fin, sizeof(t_fin), "En cours");

    char titre_dlg[64];
    snprintf(titre_dlg, sizeof(titre_dlg), "Details du Dossier #%d", nd->data.id_dossier);
    GtkWidget *dlg = creer_dialog_modal(ui, titre_dlg, 500);

    GtkWidget *btn_close = creer_bouton_colore("Fermer", "#1a73e8");
    gtk_widget_set_margin_bottom(btn_close, 12);
    gtk_widget_set_margin_end(btn_close, 14);
    gtk_dialog_add_action_widget(GTK_DIALOG(dlg), btn_close, GTK_RESPONSE_CLOSE);
    gtk_widget_set_can_default(btn_close, TRUE);

    GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *card_inner = NULL;
    GtkWidget *card = creer_carte(&COL_KPI_CARD, GTK_ORIENTATION_VERTICAL, 10, 18, 14, &card_inner);
    definir_padding_widget(card, 14, 12);

    GtkWidget *hdr = gtk_label_new(NULL);
    const char *st_col = (nd->data.statut == STATUT_TERMINE) ? "#137333" : "#b06000";
    definir_markup_fmt(hdr,
        "<span size='large' weight='bold' foreground='#1b2a4a'>Dossier Medical #%d</span>  "
        "<span weight='bold' foreground='%s'>[%s]</span>",
        nd->data.id_dossier, st_col,
        nd->data.statut == STATUT_TERMINE ? "TERMINE" : "EN COURS");
    gtk_widget_set_halign(hdr, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(card_inner), hdr, FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 7);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);

    char pat_buf[140], info_buf[64], box_buf[64];
    snprintf(pat_buf, sizeof(pat_buf), "%s %s (ID #%d)",
             np ? np->data.nom : "Inconnu", np ? np->data.prenom : "", nd->data.id_patient);
    snprintf(info_buf, sizeof(info_buf), "%d ans  |  Groupe %s",
             np ? np->data.age : 0, np ? np->data.groupe_sanguin : "-");
    snprintf(box_buf, sizeof(box_buf), "%s  |  Box #%d",
             priorite_label(nd->data.priorite), nd->data.id_box);

    int r = 0;
    ajouter_ligne_detail(grid, r++, "Patient :", pat_buf);
    ajouter_ligne_detail(grid, r++, "Profil :", info_buf);
    ajouter_ligne_detail(grid, r++, "Antecedents :", (np && np->data.antecedents[0]) ? np->data.antecedents : "Aucun");
    ajouter_ligne_detail(grid, r++, "Triage :", box_buf);
    ajouter_ligne_detail(grid, r++, "Motif :", nd->data.motif);
    ajouter_ligne_detail(grid, r++, "Arrivee :", t_arr);
    ajouter_ligne_detail(grid, r++, "Debut soin :", t_deb);
    ajouter_ligne_detail(grid, r++, "Fin soin :", t_fin);
    ajouter_ligne_detail(grid, r++, "Medecin :", nd->data.medecin);
    ajouter_ligne_detail(grid, r++, "Diagnostic :", nd->data.diagnostic);
    ajouter_ligne_detail(grid, r++, "Prescription :", nd->data.prescription[0] ? nd->data.prescription : "-");
    ajouter_ligne_detail(grid, r++, "Mode de sortie :", orientation_label(nd->data.orientation));

    gtk_box_pack_start(GTK_BOX(card_inner), grid, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(area), card);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_CLOSE);
    gtk_widget_show_all(dlg);
    executer_dialog_modal(dlg);
}

static void on_filtre_dossier_changed(GtkComboBox *combo, gpointer data) {
    (void)combo;
    AppUI *ui = (AppUI *)data;
    gtk_tree_model_filter_refilter(ui->filter_dossiers);
}

static void on_verifier_escalades(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    int n = verifier_et_escalader(ui->sys->files, time(NULL), ui->sys->mode_demo_escalade);
    char msg[120];
    snprintf(msg, sizeof(msg), n > 0 ? "%d patient(s) escalade(s) vers une priorite superieure !" : "Aucune escalade necessaire pour le moment.", n);
    afficher_info(ui, msg);
    rafraichir_temps_reel(ui);
}

static void on_undo(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    char msg[150];
    annuler_derniere_action(ui->sys, msg, sizeof(msg));
    afficher_info(ui, msg);
    rafraichir_tout(ui);
}

/* Passe en mode demo (10-20s) ou en mode reel (10-30 min) pour les escalades */
static void on_toggle_demo(GtkToggleButton *btn, gpointer data) {
    AppUI *ui = (AppUI *)data;
    ui->sys->mode_demo_escalade = gtk_toggle_button_get_active(btn) ? 1 : 0;
    afficher_info(ui, ui->sys->mode_demo_escalade
                  ? "Mode demo active : escalade automatique toutes les 10-20s."
                  : "Mode reel active : escalade toutes les 10-30 min.");
}

/* Ouvre le dialogue natif "Enregistrer sous" du systeme pour exporter le rapport .txt */
static void on_exporter_rapport(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    GtkFileChooserNative *nat = gtk_file_chooser_native_new(
        "Exporter le rapport d'activite", GTK_WINDOW(ui->window),
        GTK_FILE_CHOOSER_ACTION_SAVE, "Enregistrer", "Annuler");
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(nat), TRUE);

    GtkFileFilter *flt_txt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt_txt, "Fichiers texte (*.txt)");
    gtk_file_filter_add_pattern(flt_txt, "*.txt");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(nat), flt_txt);

    GtkFileFilter *flt_all = gtk_file_filter_new();
    gtk_file_filter_set_name(flt_all, "Tous les fichiers (*)");
    gtk_file_filter_add_pattern(flt_all, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(nat), flt_all);

    gchar *cwd = g_get_current_dir();
    gchar *data_dir = g_build_filename(cwd, "data", NULL);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(nat), data_dir);
    g_free(data_dir);
    g_free(cwd);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(nat), "rapport_urgences.txt");

    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(nat)) == GTK_RESPONSE_ACCEPT) {
        char *chemin = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(nat));
        if (chemin != NULL) {
            if (exporter_rapport_txt(ui->sys, chemin)) {
                gchar *msg = g_strdup_printf("Rapport enregistre :\n%s", chemin);
                afficher_popup(ui, GTK_MESSAGE_INFO, "Export reussi", msg);
                g_free(msg);
                afficher_info(ui, "Rapport texte exporte.");
            } else {
                afficher_popup(ui, GTK_MESSAGE_ERROR, "Erreur d'export", "Impossible d'ecrire le rapport a cet emplacement.");
            }
            g_free(chemin);
        }
    }
    g_object_unref(nat);
}

static gboolean on_accel_undo(GtkAccelGroup *ag, GObject *obj, guint key, GdkModifierType mod, gpointer data) {
    (void)ag; (void)obj; (void)key; (void)mod;
    AppUI *ui = (AppUI *)data;
    on_undo(NULL, ui);
    return TRUE;
}

static gboolean on_accel_export(GtkAccelGroup *ag, GObject *obj, guint key, GdkModifierType mod, gpointer data) {
    (void)ag; (void)obj; (void)key; (void)mod;
    AppUI *ui = (AppUI *)data;
    on_exporter_rapport(NULL, ui);
    return TRUE;
}

static gboolean on_accel_nouveau_patient(GtkAccelGroup *ag, GObject *obj, guint key, GdkModifierType mod, gpointer data) {
    (void)ag; (void)obj; (void)key; (void)mod;
    AppUI *ui = (AppUI *)data;
    gtk_notebook_set_current_page(GTK_NOTEBOOK(ui->notebook), TAB_PATIENTS);
    on_effacer_form_patient(NULL, ui);
    return TRUE;
}

/* Timer GTK appele toutes les 5 secondes pour verifier les escalades auto et maj les chronos */
static gboolean on_timer_tick(gpointer data) {
    AppUI *ui = (AppUI *)data;
    int n = verifier_et_escalader(ui->sys->files, time(NULL), ui->sys->mode_demo_escalade);
    if (n > 0) {
        char msg[120];
        snprintf(msg, sizeof(msg), "[Auto] %d patient(s) escalade(s) (anti-famine).", n);
        afficher_info(ui, msg);
    }
    rafraichir_temps_reel(ui);
    return G_SOURCE_CONTINUE;
}

/* Stoppe proprement le timer quand on ferme la fenetre principale */
static void on_window_destroy(GtkWidget *w, gpointer data) {
    (void)w;
    AppUI *ui = (AppUI *)data;
    if (ui->timer_id > 0) {
        g_source_remove(ui->timer_id);
        ui->timer_id = 0;
    }
    ui->window = NULL;
}

/* ==================== CONSTRUCTION DES 5 ONGLETS ==================== */

/* Fabrique une des 4 petites cartes KPI du haut du tableau de bord */
static GtkWidget *creer_kpi_card(const char *titre, GtkWidget **val_label) {
    GtkWidget *inner = NULL;
    GtkWidget *card = creer_carte(&COL_KPI_CARD, GTK_ORIENTATION_VERTICAL, 6, 16, 14, &inner);

    GtkWidget *lbl_titre = gtk_label_new(NULL);
    definir_markup_fmt(lbl_titre, "<span foreground='#5f6368' weight='bold'>%s</span>", titre);

    *val_label = gtk_label_new("0");
    gtk_box_pack_start(GTK_BOX(inner), lbl_titre, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), *val_label, FALSE, FALSE, 0);
    return card;
}

static GtkWidget *construire_onglet_dashboard(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    definir_padding_widget(vbox, 14, 14);

    /* KPIs */
    GtkWidget *hbox_kpi = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_set_homogeneous(GTK_BOX(hbox_kpi), TRUE);
    gtk_box_pack_start(GTK_BOX(hbox_kpi), creer_kpi_card("En attente", &ui->lbl_kpi_attente), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox_kpi), creer_kpi_card("Box occupes", &ui->lbl_kpi_soins), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox_kpi), creer_kpi_card("Soins termines", &ui->lbl_kpi_termines), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox_kpi), creer_kpi_card("Attente moyenne", &ui->lbl_kpi_temps), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), hbox_kpi, FALSE, FALSE, 0);

    /* Carte Saturation & Repartition par priorite */
    GtkWidget *sat_inner = NULL;
    GtkWidget *sat_card = creer_carte(&COL_KPI_CARD, GTK_ORIENTATION_VERTICAL, 12, 16, 14, &sat_inner);

    ui->draw_saturation = gtk_drawing_area_new();
    gtk_widget_set_size_request(ui->draw_saturation, -1, 28);
    g_signal_connect(ui->draw_saturation, "draw", G_CALLBACK(on_draw_saturation), ui);
    gtk_box_pack_start(GTK_BOX(sat_inner), ui->draw_saturation, FALSE, FALSE, 0);

    GtkWidget *hbox_prio = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_set_homogeneous(GTK_BOX(hbox_prio), TRUE);
    int i;
    for (i = 0; i < NB_PRIORITES; i++) {
        GtkWidget *p_inner = NULL;
        GtkWidget *p_card = creer_carte(&COL_PRIO_CARDS[i], GTK_ORIENTATION_HORIZONTAL, 0, 12, 8, &p_inner);
        ui->lbl_prio_counts[i] = gtk_label_new("");
        gtk_box_pack_start(GTK_BOX(p_inner), ui->lbl_prio_counts[i], TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(hbox_prio), p_card, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(sat_inner), hbox_prio, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), sat_card, FALSE, FALSE, 0);

    /* Carte Apercu prochain patient */
    GtkWidget *next_inner = NULL;
    GtkWidget *next_card = creer_carte(&COL_KPI_CARD, GTK_ORIENTATION_HORIZONTAL, 10, 16, 14, &next_inner);

    ui->lbl_next_patient = gtk_label_new("");
    gtk_widget_set_halign(ui->lbl_next_patient, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(ui->lbl_next_patient), TRUE);
    gtk_box_pack_start(GTK_BOX(next_inner), ui->lbl_next_patient, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), next_card, FALSE, FALSE, 0);

    /* Boutons d'action */
    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    ajouter_bouton_box(actions, "Appeler Patient Suivant", "#1a73e8", G_CALLBACK(on_appeler_suivant), ui, 0);
    ajouter_bouton_box(actions, "Verifier Escalades", "#b06000", G_CALLBACK(on_verifier_escalades), ui, 0);
    ui->btn_undo_dash = ajouter_bouton_box(actions, "Annuler (Ctrl+Z)", "#5f6368", G_CALLBACK(on_undo), ui, 0);
    ajouter_bouton_box(actions, "Exporter Rapport (Ctrl+E)", "#137333", G_CALLBACK(on_exporter_rapport), ui, 0);
    gtk_box_pack_start(GTK_BOX(vbox), actions, FALSE, FALSE, 0);

    ui->chk_demo = gtk_check_button_new_with_label("Mode demo soutenance (escalade rapide : 10s / 15s / 20s au lieu de 10-30 min)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->chk_demo), ui->sys->mode_demo_escalade);
    g_signal_connect(ui->chk_demo, "toggled", G_CALLBACK(on_toggle_demo), ui);
    gtk_box_pack_start(GTK_BOX(vbox), ui->chk_demo, FALSE, FALSE, 0);

    return vbox;
}

static GtkWidget *construire_onglet_patients(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    definir_padding_widget(vbox, 12, 12);

    GtkWidget *frame = gtk_frame_new(" Fiche Patient ");
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    definir_padding_widget(grid, 12, 10);
    gtk_container_add(GTK_CONTAINER(frame), grid);

    ui->ent_p_nom = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(ui->ent_p_nom), MAX_NOM - 1);
    ui->ent_p_prenom = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(ui->ent_p_prenom), MAX_NOM - 1);
    ui->spin_p_age = gtk_spin_button_new_with_range(0, 120, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->spin_p_age), 30);
    ui->ent_p_tel = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(ui->ent_p_tel), MAX_TEL - 1);

    ui->combo_p_sang = gtk_combo_box_text_new();
    int i;
    for (i = 0; i < NB_GROUPES_SANGUINS; i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_p_sang), GROUPES_SANGUINS[i]);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui->combo_p_sang), 0);

    ui->ent_p_ant = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(ui->ent_p_ant), MAX_TEXTE - 1);

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Nom:"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_nom, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Prenom:"), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_prenom, 3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Age:"), 4, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->spin_p_age, 5, 0, 1, 1);

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Tel:"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_tel, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Sang:"), 2, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->combo_p_sang, 3, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Antecedents:"), 4, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ui->ent_p_ant, 5, 1, 1, 1);

    GtkWidget *btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    ajouter_bouton_box(btns, "Ajouter Patient", "#1a73e8", G_CALLBACK(on_ajouter_patient), ui, 0);
    ajouter_bouton_box(btns, "Modifier Selectionne", "#137333", G_CALLBACK(on_modifier_patient), ui, 0);
    ajouter_bouton_box(btns, "Supprimer Selectionne", "#c5221f", G_CALLBACK(on_supprimer_patient), ui, 0);
    ajouter_bouton_box(btns, "Nouveau / Effacer", "#5f6368", G_CALLBACK(on_effacer_form_patient), ui, 0);
    ajouter_bouton_box(btns, "Admettre ce patient ->", "#b06000", G_CALLBACK(on_aller_admettre_patient), ui, 1);

    ui->ent_p_search = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->ent_p_search), "Rechercher par ID, nom, prenom, telephone ou groupe sanguin...");
    g_signal_connect(ui->ent_p_search, "search-changed", G_CALLBACK(on_search_patient_changed), ui);

    ui->store_patients = gtk_list_store_new(7, G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING,
                                            G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    ui->tree_patients = creer_tree_filtre_trie(ui->store_patients, &ui->filter_patients, cb_filtrer_patient, ui);

    static const ColonneDef cols_p[] = {
        {"ID", 0, 0}, {"Nom", 1, 1}, {"Prenom", 2, 2}, {"Age", 3, 3},
        {"Sang", 4, 4}, {"Telephone", 5, -1}, {"Antecedents", 6, -1}
    };
    ajouter_colonnes_table(ui->tree_patients, cols_p, (int)(sizeof(cols_p) / sizeof(cols_p[0])));

    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(ui->tree_patients));
    g_signal_connect(sel, "changed", G_CALLBACK(on_selection_patient), ui);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), ui->tree_patients);

    gtk_box_pack_start(GTK_BOX(vbox), frame, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), btns, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), ui->ent_p_search, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
    return vbox;
}

static GtkWidget *construire_onglet_admissions(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    definir_padding_widget(vbox, 12, 12);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    ui->store_adm_patients = gtk_list_store_new(2, G_TYPE_INT, G_TYPE_STRING);
    ui->combo_adm_patient = gtk_combo_box_new_with_model(GTK_TREE_MODEL(ui->store_adm_patients));
    g_object_unref(ui->store_adm_patients);
    GtkCellRenderer *r_pat = gtk_cell_renderer_text_new();
    gtk_cell_layout_pack_start(GTK_CELL_LAYOUT(ui->combo_adm_patient), r_pat, TRUE);
    gtk_cell_layout_set_attributes(GTK_CELL_LAYOUT(ui->combo_adm_patient), r_pat, "text", 1, NULL);

    ui->combo_adm_prio = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_adm_prio), "P1 - Critique (Rouge)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_adm_prio), "P2 - Urgent (Orange)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_adm_prio), "P3 - Modere (Jaune)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_adm_prio), "P4 - Mineur (Vert)");
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui->combo_adm_prio), 2);

    ui->ent_adm_motif = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(ui->ent_adm_motif), MAX_TEXTE - 1);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ui->ent_adm_motif), "Motif d'urgence...");

    gtk_box_pack_start(GTK_BOX(hbox), gtk_label_new("Patient:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), ui->combo_adm_patient, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), ui->combo_adm_prio, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), ui->ent_adm_motif, TRUE, TRUE, 0);
    ajouter_bouton_box(hbox, "Admettre en File", "#1a73e8", G_CALLBACK(on_admettre_patient), ui, 0);

    ui->store_file = gtk_list_store_new(8, G_TYPE_INT, G_TYPE_STRING, G_TYPE_INT,
                                        G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
                                        G_TYPE_STRING, G_TYPE_STRING);
    ui->tree_file = gtk_tree_view_new_with_model(GTK_TREE_MODEL(ui->store_file));
    g_object_unref(ui->store_file);
    const char *titres[6] = {"Adm #", "Priorite", "ID Patient", "Patient", "Motif", "Attente"};
    int c;
    for (c = 0; c < 6; c++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        g_object_set(r, "xpad", 8, "ypad", 5, NULL);
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(
            titres[c], r, "text", c, "cell-background", 6, "foreground", 7, NULL);
        gtk_tree_view_column_set_resizable(col, TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(ui->tree_file), col);
    }

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), ui->tree_file);

    GtkWidget *queue_actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    ajouter_bouton_box(queue_actions, "Escalader Priorite Selectionnee", "#b06000", G_CALLBACK(on_escalader_selection), ui, 0);
    ajouter_bouton_box(queue_actions, "Retirer de la File", "#c5221f", G_CALLBACK(on_retirer_selection), ui, 0);

    gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), queue_actions, FALSE, FALSE, 0);
    return vbox;
}

static GtkWidget *construire_onglet_box(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    definir_padding_widget(vbox, 12, 12);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    ajouter_bouton_box(top, "Appeler Prochain Patient -> Affecter Box Compatible", "#1a73e8", G_CALLBACK(on_appeler_suivant), ui, 0);
    ui->btn_undo_box = ajouter_bouton_box(top, "Annuler (Ctrl+Z)", "#5f6368", G_CALLBACK(on_undo), ui, 0);
    gtk_box_pack_start(GTK_BOX(vbox), top, FALSE, FALSE, 0);

    /* 3 colonnes regroupees par niveau de box (Reanimation, Soins Urgents, Consultation) */
    GtkWidget *cols = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_set_homogeneous(GTK_BOX(cols), TRUE);
    const char *tier_titres[3] = {
        "Reanimation (P1 / secours P2)",
        "Soins Urgents (P2 / secours P3-P4)",
        "Consultation (P3-P4)"
    };

    int t;
    for (t = 0; t < 3; t++) {
        GtkWidget *col_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
        GtkWidget *lbl_tier = gtk_label_new(NULL);
        definir_markup_fmt(lbl_tier, "<span weight='bold' foreground='#1b2a4a'>%s</span>", tier_titres[t]);
        gtk_box_pack_start(GTK_BOX(col_box), lbl_tier, FALSE, FALSE, 0);

        int j;
        for (j = 0; j < 2; j++) {
            int i = t * 2 + j;
            GtkWidget *card_inner = NULL;
            GtkWidget *card = creer_carte(&COL_BOX_LIBRE, GTK_ORIENTATION_VERTICAL, 10, 16, 14, &card_inner);

            ui->box_cards[i] = card;
            ui->box_labels[i] = gtk_label_new("");
            gtk_label_set_justify(GTK_LABEL(ui->box_labels[i]), GTK_JUSTIFY_CENTER);
            gtk_label_set_line_wrap(GTK_LABEL(ui->box_labels[i]), TRUE);
            ui->box_buttons[i] = creer_bouton_colore("Terminer le soin", "#c5221f");
            g_object_set_data(G_OBJECT(ui->box_buttons[i]), "box_idx", GINT_TO_POINTER(i));
            g_signal_connect(ui->box_buttons[i], "clicked", G_CALLBACK(on_terminer_box), ui);

            gtk_box_pack_start(GTK_BOX(card_inner), ui->box_labels[i], TRUE, TRUE, 0);
            gtk_box_pack_start(GTK_BOX(card_inner), ui->box_buttons[i], FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(col_box), card, TRUE, TRUE, 0);
        }
        gtk_box_pack_start(GTK_BOX(cols), col_box, TRUE, TRUE, 0);
    }

    gtk_box_pack_start(GTK_BOX(vbox), cols, TRUE, TRUE, 0);
    return vbox;
}

static GtkWidget *construire_onglet_dossiers(AppUI *ui) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    definir_padding_widget(vbox, 12, 12);

    ui->lbl_stats_detail = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(vbox), ui->lbl_stats_detail, FALSE, FALSE, 0);

    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    ui->combo_dos_filtre = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_dos_filtre), "Tous les dossiers");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_dos_filtre), "En cours uniquement");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ui->combo_dos_filtre), "Termines uniquement");
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui->combo_dos_filtre), 0);
    g_signal_connect(ui->combo_dos_filtre, "changed", G_CALLBACK(on_filtre_dossier_changed), ui);

    GtkWidget *lbl_hint = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(lbl_hint), "<span size='small' foreground='#5f6368'>Double-cliquez sur un dossier pour voir les details complets.</span>");

    gtk_box_pack_start(GTK_BOX(toolbar), gtk_label_new("Filtre :"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), ui->combo_dos_filtre, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), lbl_hint, TRUE, TRUE, 0);
    ajouter_bouton_box(toolbar, "Exporter Rapport (.txt)", "#137333", G_CALLBACK(on_exporter_rapport), ui, 1);
    gtk_box_pack_start(GTK_BOX(vbox), toolbar, FALSE, FALSE, 0);

    ui->store_dossiers = gtk_list_store_new(12, G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING,
                                            G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING,
                                            G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
                                            G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    ui->tree_dossiers = creer_tree_filtre_trie(ui->store_dossiers, &ui->filter_dossiers, cb_filtrer_dossier, ui);

    static const ColonneDef cols_d[] = {
        {"Dossier #", 0, 0}, {"Patient", 1, 1}, {"Priorite", 2, 2}, {"Box", 3, 3},
        {"Motif", 4, -1}, {"Attente", 5, -1}, {"Duree soin", 6, -1}, {"Statut", 7, 7},
        {"Sortie", 11, 11}, {"Medecin", 8, -1}, {"Diagnostic", 9, -1}, {"Prescription", 10, -1}
    };
    ajouter_colonnes_table(ui->tree_dossiers, cols_d, (int)(sizeof(cols_d) / sizeof(cols_d[0])));
    g_signal_connect(ui->tree_dossiers, "row-activated", G_CALLBACK(on_dossier_double_clic), ui);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), ui->tree_dossiers);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);
    return vbox;
}

/* Charge l'icone JPEG depuis assets/ (taille <= 0 pour garder la taille d'origine) */
static GdkPixbuf *charger_icone_frankenstein(int taille) {
    const char *chemin = "assets/frankenstein.jpg";
    if (taille > 0) {
        return gdk_pixbuf_new_from_file_at_scale(chemin, taille, taille, TRUE, NULL);
    }
    return gdk_pixbuf_new_from_file(chemin, NULL);
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    AppUI *ui = (AppUI *)user_data;
    if (ui->window != NULL) {
        gtk_window_present(GTK_WINDOW(ui->window));
        return;
    }

    GdkPixbuf *pix_fenetre = charger_icone_frankenstein(0);
    if (pix_fenetre != NULL) {
        gtk_window_set_default_icon(pix_fenetre);
    }

    ui->window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(ui->window), "Clinique Dr. Frankenstein - Urgences ENSI");
    if (pix_fenetre != NULL) {
        gtk_window_set_icon(GTK_WINDOW(ui->window), pix_fenetre);
        g_object_unref(pix_fenetre);
    }
    gtk_window_set_default_size(GTK_WINDOW(ui->window), 1120, 720);
    g_signal_connect(ui->window, "destroy", G_CALLBACK(on_window_destroy), ui);

    /* On branche les raccourcis clavier Ctrl+Z (Undo), Ctrl+E (Export), Ctrl+N (Nouveau patient) */
    GtkAccelGroup *accel = gtk_accel_group_new();
    gtk_window_add_accel_group(GTK_WINDOW(ui->window), accel);
    gtk_accel_group_connect(accel, GDK_KEY_z, GDK_CONTROL_MASK, GTK_ACCEL_VISIBLE,
                            g_cclosure_new(G_CALLBACK(on_accel_undo), ui, NULL));
    gtk_accel_group_connect(accel, GDK_KEY_e, GDK_CONTROL_MASK, GTK_ACCEL_VISIBLE,
                            g_cclosure_new(G_CALLBACK(on_accel_export), ui, NULL));
    gtk_accel_group_connect(accel, GDK_KEY_n, GDK_CONTROL_MASK, GTK_ACCEL_VISIBLE,
                            g_cclosure_new(G_CALLBACK(on_accel_nouveau_patient), ui, NULL));
    g_object_unref(accel);

    GtkWidget *root_inner = NULL;
    GtkWidget *root = creer_carte(&COL_FOND_FENETRE, GTK_ORIENTATION_VERTICAL, 10, 14, 12, &root_inner);
    gtk_container_add(GTK_CONTAINER(ui->window), root);

    /* En-tete avec l'icone de Dr. Frankenstein, le titre et les noms de l'equipe */
    GtkWidget *header_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_halign(header_box, GTK_ALIGN_CENTER);

    GdkPixbuf *pix_icon = charger_icone_frankenstein(48);
    if (pix_icon != NULL) {
        GtkWidget *img_icon = gtk_image_new_from_pixbuf(pix_icon);
        g_object_unref(pix_icon);
        gtk_box_pack_start(GTK_BOX(header_box), img_icon, FALSE, FALSE, 0);
    }

    GtkWidget *title_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(title),
        "<span size='xx-large' weight='bold' foreground='#1b2a4a'>Clinique Dr. Frankenstein</span>");
    gtk_widget_set_halign(title, GTK_ALIGN_START);

    GtkWidget *subtitle = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(subtitle),
        "<span size='small' foreground='#5f6368'>It's Alive! (0 erreurs de compilation) — Realise par <b>Fawaz Assayis</b>, <b>Sarra Ben Salem</b> &amp; <b>Tesnime Tebourbi</b> (ENSI II1)</span>");
    gtk_widget_set_halign(subtitle, GTK_ALIGN_START);

    gtk_box_pack_start(GTK_BOX(title_vbox), title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(title_vbox), subtitle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(header_box), title_vbox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root_inner), header_box, FALSE, FALSE, 0);

    GtkWidget *banner_inner = NULL;
    ui->banner_box = creer_carte(&COL_BAN_NORMAL, GTK_ORIENTATION_HORIZONTAL, 0, 16, 10, &banner_inner);
    ui->lbl_banner = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(banner_inner), ui->lbl_banner, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(root_inner), ui->banner_box, FALSE, FALSE, 0);

    ui->notebook = gtk_notebook_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(ui->notebook), construire_onglet_dashboard(ui),  gtk_label_new("Tableau de bord"));
    gtk_notebook_append_page(GTK_NOTEBOOK(ui->notebook), construire_onglet_patients(ui),   gtk_label_new("Patients (ABR)"));
    gtk_notebook_append_page(GTK_NOTEBOOK(ui->notebook), construire_onglet_admissions(ui), gtk_label_new("Admissions & File"));
    gtk_notebook_append_page(GTK_NOTEBOOK(ui->notebook), construire_onglet_box(ui),        gtk_label_new("Prises en charge & Box"));
    gtk_notebook_append_page(GTK_NOTEBOOK(ui->notebook), construire_onglet_dossiers(ui),   gtk_label_new("Dossiers & Stats"));
    gtk_box_pack_start(GTK_BOX(root_inner), ui->notebook, TRUE, TRUE, 0);

    ui->lbl_status = gtk_label_new("");
    gtk_widget_set_halign(ui->lbl_status, GTK_ALIGN_START);
    afficher_info(ui, "Pret. Raccourcis : Ctrl+N (Nouveau patient), Ctrl+Z (Annuler), Ctrl+E (Exporter).");
    gtk_box_pack_start(GTK_BOX(root_inner), ui->lbl_status, FALSE, FALSE, 0);

    rafraichir_tout(ui);
    ui->timer_id = g_timeout_add_seconds(5, on_timer_tick, ui);
    gtk_widget_show_all(ui->window);
}

/* Point d'entree de l'interface GTK : lance la boucle principale et attend la fermeture */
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
