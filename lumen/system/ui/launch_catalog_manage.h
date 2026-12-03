static int launcher_manage_indices(int *indices) {
    int n = 0;
    /* Keep system information available, without interleaving it with the
       list of apps the reader can arrange on Home. */
    for (int system = 0; system <= 1; system++)
        for (int i = 0; i < APP_LIMIT; i++) {
            int id = launcher_order[i];
            if (!app_package_deleted(id) && app_package_installed(id) &&
                app_package_system_only(id) == system)
                indices[n++] = i;
        }
    return n;
}
