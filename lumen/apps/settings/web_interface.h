/* Settings-owned Web Interface controls. The host still owns the LAN server. */
enum { WEB_REPLY=9 };
static int web_running,web_paired,web_port,web_timeout;
static char web_address[128],web_code[24];

static void web_request(const char *operation,const char *value) {
    lumen_service("transfer",operation,value,WEB_REPLY);
}
static void web_response(int ok) {
    web_running=lumen_number("running");web_paired=lumen_number("paired");
    web_port=lumen_number("port");web_timeout=lumen_number("timeout");
    lumen_string("address",web_address,sizeof(web_address));
    lumen_string("code",web_code,sizeof(web_code));
    if(!ok && (screen==WEB || screen==WEB_OPTIONS)) {
        char error[256];
        if(lumen_string("error",error,sizeof(error)) && *error)lumen_request("notify","",error,0);
    }
}
static void draw_web_interface(void) {
    if(screen==WEB_OPTIONS) {
        lumen_page(name(WEB));
        char number[16];
        snprintf(number,sizeof(number),"%d",web_port);
        lumen_textfield("port",word("Server-Port","Server port","Port du serveur"),number);
        snprintf(number,sizeof(number),"%d",web_timeout);
        lumen_textfield("timeout",word("Inaktivität (Minuten)","Idle timeout (minutes)","Inactivité (minutes)"),number);
        return;
    }
    ui_paint_heading(name(WEB),1);
    lumen_icon_action("settings",528,74,IC_SETTINGS);
    lumen_text(30,145,430,48,word("Transfer-Server","Transfer server","Serveur de transfert"),PAINT_HEADING,0,1);
    lumen_toggle_action("server",492,150,web_running);
    ui_paint_line(28,207,572,207,1,189);
    if(!web_running) {
        lumen_wrapped(30,244,542,204,word(
            "Bücher und Fotos übertragen, Notizen exportieren und eigene Apps installieren. Aktiviere den Server und öffne den QR-Code im selben WLAN.",
            "Transfer books and photos, export notes and install apps. Start the server and scan the QR code on the same Wi-Fi network.",
            "Transférez des livres et des photos, exportez vos notes et installez des apps. Démarrez le serveur et scannez le code QR sur le même réseau Wi-Fi."),PAINT_TITLE,5);
        lumen_wrapped(30,484,542,124,word(
            "Der Server pausiert im Ruhemodus. Beim nächsten Start wird die aktuelle WLAN-Adresse angezeigt.",
            "The server stops when the Kindle sleeps. Starting it again shows the current Wi-Fi address.",
            "Le serveur s’arrête pendant la veille. Redémarrez-le pour afficher l’adresse Wi-Fi actuelle."),PAINT_BODY,4);
        return;
    }
    lumen_schedule(2200);
    lumen_text(30,216,542,40,web_paired ?
        word("Verbunden · Zugriff bestätigt","Connected · access granted","Connecté · accès autorisé") :
        word("Bereit · im selben WLAN öffnen","Ready · open on the same Wi-Fi","Prêt · ouvrir sur le même Wi-Fi"),PAINT_BODY,0,1);
    lumen_text(30,255,542,31,word("ADRESSE","ADDRESS","ADRESSE"),PAINT_SECONDARY,100,1);
    lumen_wrapped(30,290,542,64,*web_address ? web_address : word("Keine WLAN-Adresse","No Wi-Fi address","Aucune adresse Wi-Fi"),PAINT_HEADING,2);
    if(*web_address) {
        char url[160];
        snprintf(url,sizeof(url),"%s/#%s",web_address,web_code);
        lumen_qr(180,355,240,url);
    }
    ui_paint_text(28,596,544,35,word("Verbindungscode","Pairing code","Code de connexion"),PAINT_SECONDARY);
    ui_paint_text(28,630,544,62,web_code,PAINT_DISPLAY);
    char label[120];
    snprintf(label,sizeof(label),word("Automatisches Ende nach %d min ohne Zugriff",
        "Stops after %d minutes of inactivity","Arrêt après %d minutes d’inactivité"),web_timeout);
    ui_paint_text(28,696,544,30,label,PAINT_SECONDARY);
}
