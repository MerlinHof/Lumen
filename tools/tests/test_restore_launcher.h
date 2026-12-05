static void test_restore_launcher_defaults(void) {
    const char *initial_root=data_root;
    int initial_order[APP_LIMIT],initial_visible[APP_LIMIT],initial_dirty=v1_dirty;
    memcpy(initial_order,launcher_order,sizeof(initial_order));
    memcpy(initial_visible,launcher_visible,sizeof(initial_visible));
    char profile[]="/tmp/lumen-reset-apps-XXXXXX";
    assert(mkdtemp(profile));
    data_root=profile;
    int notes=app_package_find("lumen.notes"),calculator=app_package_find("lumen.calculator"),
        keyboard=app_package_find("lumen.keyboard");
    assert(notes>=0 && calculator>=0 && keyboard>=0);
    launcher_defaults();
    launcher_apply(&calculator,1);
    launcher_visible[notes]=0;
    assert(launcher_save());

    tap_component17("restore-app-defaults");
    assert(strstr(app_process_frame(),"Reihenfolge und Sichtbarkeit"));
    tap_component17("cancel");
    assert(launcher_order[0]==calculator && !launcher_visible[notes]);
    tap_component17("restore-app-defaults");
    tap17(20,25);
    assert(launcher_order[0]==calculator && !launcher_visible[notes]);

    /* A blocked atomic write must not leave the live launcher reset. */
    char order_path[2048],blocked[2048],revision[2048];
    local_path(order_path,sizeof(order_path),"launcher-order.txt");
    local_path(blocked,sizeof(blocked),"launcher-order.txt.tmp");
    local_path(revision,sizeof(revision),"launcher-order-revision");
    assert(!mkdir(blocked,0700));
    tap_component17("restore-app-defaults");
    tap_component17("confirm");
    assert(launcher_order[0]==calculator && !launcher_visible[notes]);
    notification_dismiss();ui_draw();
    assert(!rmdir(blocked));

    tap_component17("restore-app-defaults");
    tap_component17("confirm");
    assert(launcher_order[0]!=calculator && launcher_visible[notes] && !launcher_visible[keyboard]);
    assert(!launcher_order_revision_current() && access(revision,F_OK));
    launcher_apply(&calculator,1);
    launcher_visible[notes]=0;
    assert(launcher_load());
    assert(launcher_order[0]!=calculator && launcher_visible[notes] && !launcher_visible[keyboard]);
    assert(!unlink(order_path) && !rmdir(profile));
    data_root=initial_root;
    memcpy(launcher_order,initial_order,sizeof(initial_order));
    memcpy(launcher_visible,initial_visible,sizeof(initial_visible));
    v1_dirty=initial_dirty;
    puts("PASS Manage Apps restore: cancel, Back, write failure, factory order and visibility, persistence and no migration stamp.");
}
