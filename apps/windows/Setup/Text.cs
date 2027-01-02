using System.Collections.Generic;

namespace VaultTools.Setup
{
    /// <summary>Testi dell'installatore: inglese di partenza, italiano con il selettore in alto (o con /it).</summary>
    public static class Text
    {
        public static bool It = false;

        public static string T(string key, params object[] a)
        {
            if (!Map.TryGetValue(key, out var v)) return key;
            var s = It ? v.it : v.en;
            return a.Length > 0 ? string.Format(s, a) : s;
        }

        static readonly Dictionary<string, (string en, string it)> Map = new Dictionary<string, (string, string)>
        {
            ["app.desc"] = ("Send files to the devices on your Wi-Fi", "Invia file ai dispositivi sul tuo Wi-Fi"),
            ["side.tag"] = ("Files between devices near each other, without an account.", "File fra dispositivi vicini, senza account."),
            ["side.s1"] = ("Options", "Opzioni"), ["side.s2"] = ("Installation", "Installazione"), ["side.s3"] = ("Done", "Fatto"),
            ["side.u1"] = ("Confirm", "Conferma"), ["side.u2"] = ("Removal", "Rimozione"),
            ["side.free"] = ("Free for everyone · public source code", "Gratis per tutti · codice sorgente pubblico"),

            ["w.title"] = ("Install Vault Drop", "Installa Vault Drop"),
            ["w.title.up"] = ("Update Vault Drop", "Aggiorna Vault Drop"),
            ["w.lead"] = ("Files, folders and messages go straight to the other devices on the same Wi-Fi, encrypted. They do not pass through any server.", "File, cartelle e messaggi vanno direttamente agli altri dispositivi sullo stesso Wi-Fi, cifrati. Non passano da nessun server."),
            ["w.lead.up"] = ("Version {0} is installed. It will be replaced by version {1}: your settings stay as they are.", "È installata la versione {0}. Verrà sostituita dalla versione {1}: le tue impostazioni restano come sono."),
            ["w.folder"] = ("Install folder", "Cartella di installazione"), ["w.change"] = ("Change…", "Cambia…"),
            ["w.space"] = ("Space needed: {0}. No administrator rights needed: it is installed for your account only.", "Spazio necessario: {0}. Non servono permessi di amministratore: viene installato solo per il tuo account."),
            ["w.desktop"] = ("Create a shortcut on the desktop", "Crea un collegamento sul desktop"),
            ["w.assoc"] = ("Add “Send with Vault Drop” to the right button menu of files and folders", "Aggiungi “Invia con Vault Drop” al menu del tasto destro di file e cartelle"),
            ["w.license"] = ("By installing you accept the license (vaultsemplice.com/license): free for everyone, also for work. No account, no tracking. A small server only lets the devices find each other: files never pass through it.", "Installando accetti la licenza (vaultsemplice.com/license): gratis per tutti, anche per lavoro. Nessun account, nessun tracciamento. Un piccolo server fa solo trovare i dispositivi fra loro: i file non ci passano mai."),
            ["b.install"] = ("Install", "Installa"), ["b.update"] = ("Update", "Aggiorna"), ["b.cancel"] = ("Cancel", "Annulla"), ["b.close"] = ("Close", "Chiudi"),
            ["b.finish"] = ("Finish", "Fine"), ["b.retry"] = ("Try again", "Riprova"), ["b.closeapp"] = ("Close it and continue", "Chiudilo e continua"),

            ["p.title"] = ("Installing…", "Installazione in corso…"),
            ["step.copy"] = ("Copying the app files", "Copia dei file dell'app"), ["step.finish"] = ("Preparing the uninstaller", "Preparazione del programma di disinstallazione"),
            ["step.shortcuts"] = ("Creating shortcuts", "Creazione dei collegamenti"), ["step.register"] = ("Registering with Windows", "Registrazione in Windows"),
            ["step.done"] = ("Done", "Fatto"),

            ["d.title"] = ("Vault Drop is ready", "Vault Drop è pronto"),
            ["d.lead"] = ("You will find it in the Start menu. The first time, Windows may ask whether to let it use the network: choose the private networks, otherwise it may not find the other devices.", "Lo trovi nel menu Start. La prima volta Windows può chiedere se lasciargli usare la rete: scegli le reti private, altrimenti può non trovare gli altri dispositivi."),
            ["d.launch"] = ("Open Vault Drop now", "Apri Vault Drop adesso"),

            ["running"] = ("Vault Drop is open. Close it to continue.", "Vault Drop è aperto. Chiudilo per continuare."),
            ["err.title"] = ("Installation failed", "Installazione non riuscita"),
            ["err.payload"] = ("This installer is incomplete. Download it again from drop.vaultsemplice.com.", "Questo installatore è incompleto. Scaricalo di nuovo da drop.vaultsemplice.com."),
            ["err.folder"] = ("Choose an empty folder or the current Vault Drop folder.", "Scegli una cartella vuota oppure quella attuale di Vault Drop."),

            ["u.title"] = ("Uninstall Vault Drop", "Disinstalla Vault Drop"),
            ["u.lead"] = ("The app will be removed from this PC.", "L'app verrà rimossa da questo PC."),
            ["u.go"] = ("Uninstall", "Disinstalla"), ["u.progress"] = ("Removing…", "Rimozione in corso…"),
            ["un.step.close"] = ("Closing the app", "Chiusura dell'app"), ["un.step.files"] = ("Removing files", "Rimozione dei file"),
            ["un.step.links"] = ("Removing shortcuts", "Rimozione dei collegamenti"), ["un.step.done"] = ("Done", "Fatto"),
            ["u.done"] = ("Vault Drop has been removed", "Vault Drop è stato rimosso"),
            ["u.keep"] = ("The files you received stay in Downloads, in the Vault Drop folder. Your settings stay too, in case you install it again.", "I file che hai ricevuto restano in Download, nella cartella Vault Drop. Restano anche le impostazioni, se un giorno lo reinstalli."),
            ["u.done.lead"] = ("The files you received stay in Downloads, in the Vault Drop folder. Your settings stay too, in case you install it again.", "I file che hai ricevuto restano in Download, nella cartella Vault Drop. Restano anche le impostazioni, se un giorno lo reinstalli."),
            ["u.none"] = ("Vault Drop is not installed for this account.", "Vault Drop non è installato per questo account."),
        };
    }
}
