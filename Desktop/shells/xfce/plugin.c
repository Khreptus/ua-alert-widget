#include <libxfce4panel/libxfce4panel.h>

// Manage only the instance started by this panel item.
static void finished(GObject *source, GAsyncResult *result, gpointer data) {
  GtkWidget *button = data;
  g_subprocess_wait_finish(G_SUBPROCESS(source), result, NULL);
  if (g_object_get_data(data, "child") == source) {
    g_object_set_data(data, "child", NULL);
    gtk_widget_set_tooltip_text(button, "UA Alert · Показати карту");
  }
  g_object_unref(button);
}

static void toggle(GtkWidget *button) {
  GSubprocess *child = g_object_get_data(G_OBJECT(button), "child");
  if (child) {
    g_subprocess_send_signal(child, SIGTERM);
    return;
  }
  GError *error = NULL;
  child = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, &error, "ua-alert", NULL);
  if (!child) {
    gtk_widget_set_tooltip_text(button, error->message);
    g_clear_error(&error);
    return;
  }
  gtk_widget_set_tooltip_text(button, "UA Alert · Приховати карту");
  g_object_set_data_full(G_OBJECT(button), "child", child, g_object_unref);
  g_subprocess_wait_async(child, NULL, finished, g_object_ref(button));
}

static void cleanup(GtkWidget *button) {
  GSubprocess *child = g_object_get_data(G_OBJECT(button), "child");
  if (child) {
    g_subprocess_send_signal(child, SIGTERM);
    g_object_set_data(G_OBJECT(button), "child", NULL);
  }
}

static void construct(XfcePanelPlugin *plugin) {
  GtkWidget *button = xfce_panel_create_button();
  GtkWidget *icon = gtk_image_new_from_icon_name("ua-alert", GTK_ICON_SIZE_BUTTON);
  gtk_container_add(GTK_CONTAINER(button), icon);
  gtk_container_add(GTK_CONTAINER(plugin), button);
  xfce_panel_plugin_add_action_widget(plugin, button);
  g_signal_connect(button, "clicked", G_CALLBACK(toggle), NULL);
  g_signal_connect(button, "destroy", G_CALLBACK(cleanup), NULL);
  gtk_widget_show_all(button);
  toggle(button);
}

XFCE_PANEL_PLUGIN_REGISTER(construct)
