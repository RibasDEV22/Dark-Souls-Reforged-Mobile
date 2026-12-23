package com.dsrnative.app;

import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.graphics.PixelFormat;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.SystemClock;
import android.view.Gravity;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/** A sampler scoped to one Activity. Only completed reports cross from its worker to the UI. */
final class RuntimePanel {
    private final GameActivity activity;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private HandlerThread thread;
    private Handler worker;
    private EnhancedDialog dialog;
    private UiResearchLab uiLab;
    private EntityLab entityLab;
    private TextView detail, overlay, mimicButton, estusDetail;
    private final EstusResearch.Capture estusCapture = new EstusResearch.Capture();
    private Thread estusScan;
    private int estusScanToken;
    private String estusAssets = "RomFS ainda não verificado.";
    private boolean wanted, foreground, pinned, closed;
    private boolean mimicDraft, mimicAttacks, mimicDefense;
    private static final int[] PHANTOM_PALETTES={-1,3,2,16,20,1,4,5,7,8,9,10,11,12,13,14,15,17,18,19,21};
    private int mimicMode=0;
    private String mimicModeLabel(){
        switch(PHANTOM_PALETTES[mimicMode]){
            case -1:return "Modo: normal";
            case 3:return "Modo: invasor / vermelho";
            case 2:return "Modo: branco";
            case 16:return "Modo: paleta 16 (dourado a validar)";
            case 20:return "Modo: paleta 20 (azul a validar)";
            default:return "Modo: fantasma · paleta "+PHANTOM_PALETTES[mimicMode];
        }
    }
    private int hz = 5;
    private volatile int generation;
    private String report = "Nenhuma amostra adquirida.";
    private String lastError = "nenhum";

    RuntimePanel(GameActivity activity, boolean foreground) {
        this.activity = activity;
        this.foreground = foreground;
    }

    void openUiLab() {
        if (closed || !foreground || !activity.developerActive()) return;
        if (uiLab == null) uiLab = new UiResearchLab(activity);
        uiLab.open();
    }

    void openEntityLab() {
        if(closed||!foreground||dialog!=null||!activity.developerActive()||mimicDraft)return;
        if(entityLab==null)entityLab=new EntityLab(activity);
        entityLab.open();
    }

    void openWorld() {
        if(closed||!activity.developerActive())return;
        open();start(false);
    }

    void openEstus() {
        if (closed || !foreground || dialog != null || !activity.developerActive()) return;
        LinearLayout body = new LinearLayout(activity);
        body.setOrientation(LinearLayout.VERTICAL);
        body.addView(EnhancedDialog.text(activity, "Enhanced Estus · teste experimental offline. Walking Estus altera a restrição de movimento nativa durante o Estus. A escada ainda não foi implementada.", 13, 0xFFFFB49C));
        LinearLayout gameplay=new LinearLayout(activity);body.addView(gameplay);
        final TextView toggle=button(gameplay,walkingEstusLabel(SettingsMenu.nativeWalkingEstus(-1)),null);
        toggle.setOnClickListener(v->{
            if(!activity.developerActive()||activity.multiplayer().room!=null||mimicDraft)return;
            SettingsMenu.refreshDeveloperAccess(activity);
            final int old=SettingsMenu.nativeWalkingEstus(-1);
            final int state=SettingsMenu.nativeWalkingEstus(old==2?0:1);
            toggle.setText(walkingEstusLabel(state));
            if(state==0)android.widget.Toast.makeText(activity,"Hook TAE indisponível nesta build; consulte o log Estus.",android.widget.Toast.LENGTH_LONG).show();
        });
        LinearLayout modes = new LinearLayout(activity);
        body.addView(modes);
        button(modes, "Capturar caminhada", () -> beginEstusCapture("caminhada"));
        button(modes, "Capturar escada", () -> beginEstusCapture("escada"));
        LinearLayout actions = new LinearLayout(activity);
        body.addView(actions);
        button(actions, "Parar captura", () -> { estusCapture.stop(); pinned=false; updateOverlay(); render(); });
        button(actions, "Verificar RomFS", () -> scanEstusAssets(false));
        LinearLayout exportRow=new LinearLayout(activity);body.addView(exportRow);
        button(exportRow,"Exportar ESD local",()->scanEstusAssets(true));
        LinearLayout copy = new LinearLayout(activity);
        body.addView(copy);
        button(copy, "Copiar investigação", () -> {
            if (!activity.developerActive()) return;
            ClipboardManager clipboard = (ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
            clipboard.setPrimaryClip(ClipData.newPlainText("Enhanced Estus", estusCapture.report()+"\n"+estusAssets));
            android.widget.Toast.makeText(activity,"Relatório copiado",android.widget.Toast.LENGTH_SHORT).show();
        });
        body.addView(EnhancedDialog.text(activity,"Capture caminhada lenta, corrida e Estus parado. Na escada, capture entrada, repouso, subida/descida e saída separadamente. Volte a este menu para copiar a sequência.",12,SettingsMenu.TEXT));
        estusDetail=EnhancedDialog.text(activity,"",13,SettingsMenu.TEXT);
        body.addView(estusDetail);
        dialog=new EnhancedDialog.Builder(activity).setTitle("Enhanced Estus").setView(body).setPositiveButton("Voltar ao jogo",null).create();
        dialog.setOnDismissListener(d->{dialog=null;estusDetail=null;});
        dialog.show();
        render();
    }

    private static String walkingEstusLabel(int state){
        return state==2?"Walking Estus: ATIVO":state==1?"ATIVAR Walking Estus":"Walking Estus: hook indisponível";
    }
    private void beginEstusCapture(String mode) {
        if (closed || !foreground || !activity.developerActive() || activity.multiplayer().room != null || mimicDraft) {
            android.widget.Toast.makeText(activity,"Teste offline: saia da sala e remova o bot.",android.widget.Toast.LENGTH_LONG).show();
            return;
        }
        estusCapture.start(mode);
        pinned=true; updateOverlay();
        start(false);
        if(dialog!=null)dialog.dismiss();
    }

    private void cancelEstusScan() {
        ++estusScanToken;
        if(estusScan!=null) { estusScan.interrupt(); estusScan=null; estusAssets="Verificação interrompida."; }
    }

    private void scanEstusAssets(boolean export) {
        if(closed || !foreground || !activity.developerActive() || estusScan!=null) return;
        String path=SettingsMenu.itemGameDirectory();
        if(path==null || path.isEmpty()) { estusAssets="Diretório do jogo indisponível."; render(); return; }
        if(export && activity.multiplayer().room!=null)return;
        final java.io.File external=activity.getExternalFilesDir(null);
        if(export&&external==null){estusAssets="Armazenamento externo indisponível.";render();return;}
        int token=++estusScanToken;
        estusAssets="Verificando recursos locais (somente leitura)...";
        render();
        estusScan=new Thread(()->{
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND);
            String result;
            try { result=export?EstusResearch.exportPlayerEsd(new java.io.File(path),new java.io.File(external,"estus-research")):EstusResearch.assets(new java.io.File(path)); }
            catch(java.io.IOException|RuntimeException ex) { result="Verificação recusada: "+ex.getMessage(); }
            final String ready=result;
            ui.post(()->{
                if(token!=estusScanToken || closed || !foreground || !activity.developerActive())return;
                estusScan=null;estusAssets=ready;render();
            });
        },"DSRM Estus Assets");
        estusScan.start();
    }

    void open() {
        if (closed || dialog != null || !activity.developerActive()) return;
        LinearLayout body = new LinearLayout(activity);
        body.setOrientation(LinearLayout.VERTICAL);
        body.addView(EnhancedDialog.text(activity, "Compatibilidade: diagnóstico runtime validado apenas no DSR Switch 1.0.0. Outras versões podem não funcionar ou apresentar falhas.", 13, 0xFFFFB49C));
        LinearLayout row = new LinearLayout(activity);
        body.addView(row);
        button(row, "Iniciar", () -> start(false));
        button(row, "Pausar", () -> {
            setMimic(false);
            wanted = false;
            estusCapture.stop();
            schedule();
        });
        button(row, "Reiniciar", () -> start(true));
        LinearLayout options = new LinearLayout(activity);
        body.addView(options);
        TextView rate = button(options, hz + " Hz", null);
        rate.setOnClickListener(v -> {
            hz = hz == 1 ? 5 : hz == 5 ? 10 : 1;
            rate.setText(hz + " Hz");
            schedule();
        });
        TextView pin = button(options, pinned ? "Ocultar no jogo" : "Exibir no jogo", null);
        pin.setOnClickListener(v -> {
            pinned = !pinned;
            pin.setText(pinned ? "Ocultar no jogo" : "Exibir no jogo");
            updateOverlay();
            render();
        });
        button(options, "Copiar relatório", () -> {
            ClipboardManager clipboard = (ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
            clipboard.setPrimaryClip(ClipData.newPlainText("DSR Runtime 3.2", display()));
            android.widget.Toast.makeText(activity, "Relatório copiado", android.widget.Toast.LENGTH_SHORT).show();
        });
        LinearLayout debugRow = new LinearLayout(activity);
        body.addView(debugRow);
        mimicButton = button(debugRow, mimicLabel(), () -> {
            if(!setMimic(!mimicDraft))return;
            report = "Aguardando próxima amostra.";
            wanted = true;
            schedule();
        });
        if(activity.multiplayer().room!=null)button(debugRow,"Sair da sala",()->{activity.multiplayer().leave();android.widget.Toast.makeText(activity,"Sala encerrada localmente. Aguarde a retirada dos peers antes de spawnar o bot.",android.widget.Toast.LENGTH_LONG).show();});
        LinearLayout roleRow = new LinearLayout(activity);
        body.addView(roleRow);
        TextView role = button(roleRow, mimicModeLabel(), null);
        role.setOnClickListener(v -> {
            if(mimicDraft){android.widget.Toast.makeText(activity,"Desative o Mimic antes de trocar o modo.",android.widget.Toast.LENGTH_SHORT).show();return;}
            mimicMode=(mimicMode+1)%PHANTOM_PALETTES.length;
            role.setText(mimicModeLabel());
        });
        LinearLayout movementRow = new LinearLayout(activity);
        body.addView(movementRow);
        TextView follow = button(movementRow, attackLabel(), null);
        follow.setOnClickListener(v -> {
            if(!activity.developerActive()||activity.multiplayer().room!=null)return;
            mimicAttacks = !mimicAttacks;
            SettingsMenu.nativePlayerMimicAttacks(mimicAttacks);
            follow.setText(attackLabel());
        });
        LinearLayout defenseRow = new LinearLayout(activity);
        body.addView(defenseRow);
        TextView defense = button(defenseRow, defenseLabel(), null);
        defense.setOnClickListener(v -> {
            if(!activity.developerActive()||activity.multiplayer().room!=null)return;
            mimicDefense=!mimicDefense;
            SettingsMenu.nativePlayerMimicDefense(mimicDefense);
            defense.setText(defenseLabel());
        });
        LinearLayout captureRow = new LinearLayout(activity);
        body.addView(captureRow);
        button(captureRow,"Capturar defesa",()->beginDefenseCapture(1));
        button(captureRow,"Capturar parry",()->beginDefenseCapture(2));
        int defenseInfo=SettingsMenu.nativePlayerMimicDefenseCapture(0);
        body.addView(EnhancedDialog.text(activity,"Defesa capturada: "+(defenseInfo&255)+
            " · Parry: "+((defenseInfo>>8)&255)+
            ". Com o bot ativo, capture cada ação separadamente, parado e sem atacar. Os dados duram até fechar o jogo.",12,SettingsMenu.TEXT));
        body.addView(EnhancedDialog.text(activity, "Bot offline independente. Copia a ficha apenas no spawn; vida, posição, equipamentos e efeitos não são espelhados. Ataques e defesa têm opções separadas.", 12, SettingsMenu.TEXT));
        body.addView(EnhancedDialog.text(activity,"World Research: com a aquisição ligada, teste portas/alavancas e consulte as transições ObjAct e animações solicitadas no relatório. Somente leitura, inclusive offline.",12,SettingsMenu.TEXT));
        LinearLayout hacRow=new LinearLayout(activity);body.addView(hacRow);
        button(hacRow,"HAC · testar EZ1 (bot)",()->{
            if(!activity.developerActive()||activity.multiplayer().room!=null||!mimicDraft||mimicMode!=0||mimicAttacks||mimicDefense){android.widget.Toast.makeText(activity,"Teste exige bot normal offline, ataques OFF e nenhuma sala.",android.widget.Toast.LENGTH_LONG).show();return;}
            start(false);SettingsMenu.nativeHacTrial();if(dialog!=null)dialog.dismiss();
            android.widget.Toast.makeText(activity,"Teste experimental armado por 8 s. Movimente-se normalmente.",android.widget.Toast.LENGTH_LONG).show();
        });
        body.addView(EnhancedDialog.text(activity,"HAC 0.2: observador e teste de uma transição nativa no bot offline. Faça backup do save antes do teste. O multiplayer continua no backend legacy.",12,SettingsMenu.TEXT));
        detail = EnhancedDialog.text(activity, display(), 14, SettingsMenu.TEXT);
        body.addView(detail);
        dialog = new EnhancedDialog.Builder(activity).setTitle("Runtime · Diagnóstico")
                .setView(body).setPositiveButton("Voltar ao jogo", null).create();
        dialog.setOnDismissListener(d -> { dialog = null; detail = null; mimicButton = null; });
        dialog.show();
    }

    private TextView button(LinearLayout row, String label, Runnable action) {
        TextView view = EnhancedDialog.action(activity, label, false);
        row.addView(view, new LinearLayout.LayoutParams(0, -2, 1));
        if (action != null) view.setOnClickListener(v -> action.run());
        return view;
    }

    private void start(boolean reset) {
        if (reset) {
            report = "Aguardando primeira amostra.";
            lastError = "nenhum";
        }
        wanted = true;
        schedule();
    }

    private String mimicLabel() {
        return mimicDraft ? "Remover bot offline" : "Spawnar bot offline";
    }

    private String defenseLabel() {
        return mimicDefense ? "Sincronizar defesa: ON" : "Sincronizar defesa: OFF";
    }

    private void beginDefenseCapture(int kind) {
        if(!activity.developerActive()||activity.multiplayer().room!=null||!mimicDraft||mimicMode!=0){
            android.widget.Toast.makeText(activity,"Ative o bot normal offline primeiro.",android.widget.Toast.LENGTH_LONG).show();
            return;
        }
        if(SettingsMenu.nativePlayerMimicDefenseCapture(kind)<0){
            android.widget.Toast.makeText(activity,"Aguarde o bot aparecer e tente novamente.",android.widget.Toast.LENGTH_LONG).show();
            return;
        }
        if(dialog!=null)dialog.dismiss();
        android.widget.Toast.makeText(activity,kind==1?
            "Fique parado e segure a defesa por alguns segundos.":
            "Fique parado e faça parry algumas vezes.",android.widget.Toast.LENGTH_LONG).show();
        ui.postDelayed(()->{
            int result=SettingsMenu.nativePlayerMimicDefenseCapture(0);
            String message=(result&(1<<16))!=0?"Captura ainda aguardando o jogo.":
                (result&(1<<17))!=0?"Nenhuma ação nova capturada. Tente novamente.":
                "Captura concluída. Defesa "+(result&255)+" · Parry "+((result>>8)&255);
            android.widget.Toast.makeText(activity,message,android.widget.Toast.LENGTH_LONG).show();
        },5500);
    }

    private String attackLabel() {
        return mimicAttacks ? "Reproduzir ataques: ON" : "Reproduzir ataques: OFF";
    }

    private boolean setMimic(boolean enabled) {
        if (enabled && (!activity.developerActive() || activity.multiplayer().room!=null)) {
            android.widget.Toast.makeText(activity,"Spawn offline indisponível: saia da sala multiplayer e confirme o modo desenvolvedor.",android.widget.Toast.LENGTH_LONG).show();return false;
        }
        if(enabled)SettingsMenu.refreshDeveloperAccess(activity);
        SettingsMenu.nativePlayerMimicAttacks(mimicAttacks);
        SettingsMenu.nativePlayerMimicDefense(mimicDefense);
        if(!SettingsMenu.nativePlayerMimicMode(enabled,PHANTOM_PALETTES[mimicMode])){
            if(enabled)android.widget.Toast.makeText(activity,"Pedido recusado. Confira o diagnóstico e a versão do jogo.",android.widget.Toast.LENGTH_LONG).show();
            return !enabled;
        }
        mimicDraft = enabled;
        if (mimicButton != null) mimicButton.setText(mimicLabel());
        return true;
    }

    void foreground(boolean active) {
        foreground = active;
        if(!active&&entityLab!=null)entityLab.close();
        if (!active && uiLab != null) uiLab.clear();
        if (!active) { SettingsMenu.nativeWalkingEstus(0); setMimic(false); estusCapture.stop(); cancelEstusScan(); }
        updateOverlay();
        schedule();
    }

    private void schedule() {
        final int token = ++generation;
        if (worker != null) worker.removeCallbacksAndMessages(null);
        render();
        final boolean enabled=wanted && foreground && !closed && activity.developerActive();
        try { SettingsMenu.nativeWorldDiagnostics(enabled); } catch(RuntimeException|UnsatisfiedLinkError ignored) {}
        if (!enabled) return;
        if (worker == null) {
            thread = new HandlerThread("DSR Runtime Reader", android.os.Process.THREAD_PRIORITY_BACKGROUND);
            thread.start();
            worker = new Handler(thread.getLooper());
        }
        final int period = 1000 / hz;
        final boolean includeMimicDraft = mimicDraft;
        worker.post(new Runnable() {
            long previous, published;
            String error;
            public void run() {
                if (token != generation) return;
                long now = SystemClock.elapsedRealtimeNanos();
                String data;
                boolean running = false;
                try {
                    byte[] bytes = SettingsMenu.nativePlayerSnapshot(includeMimicDraft);
                    String sample = new String(bytes, StandardCharsets.UTF_8);
                    running = sample.startsWith("1\n");
                    int split = sample.indexOf('\n', 2);
                    if (split < 0) throw new IllegalStateException("Amostra incompleta");
                    error = split > 2 ? sample.substring(2, split) : null;
                    data = sample.substring(split + 1);
                } catch (RuntimeException | UnsatisfiedLinkError e) {
                    error = e.toString();
                    data = "Leitura indisponível\nErro JNI: "+error;
                }
                long cost = SystemClock.elapsedRealtimeNanos() - now;
                if (now - published >= 200_000_000L || published == 0) {
                    String rate = running && previous > 0 && now > previous
                            ? String.format(Locale.ROOT, "%.1f Hz", 1e9 / (now - previous)) : "—";
                    String next = "Aquisição: " + (running ? "ativa" : "aguardando o jogo")
                            + "  ·  " + rate + "  ·  " + cost / 1000 + " µs\n" + data;
                    String latestError = error;
                    final String captureSample=data;
                    boolean stillRequested=true;
                    try {if(includeMimicDraft)stillRequested=SettingsMenu.nativePlayerMimicPresent();}catch(RuntimeException|UnsatisfiedLinkError ignored){}
                    final boolean nativePendingOrPresent=stillRequested;
                    ui.post(() -> {
                        if (token != generation) return;
                        report = next;
                        if(activity.multiplayer().room!=null || !activity.developerActive()) estusCapture.stop();
                        else estusCapture.add(SystemClock.elapsedRealtime(),captureSample);
                        lastError = latestError != null ? latestError : "nenhum";
                        if(includeMimicDraft&&mimicDraft&&!nativePendingOrPresent){
                            mimicDraft=false;if(mimicButton!=null)mimicButton.setText(mimicLabel());schedule();
                        }else render();
                    });
                    published = now;
                }
                previous = running ? now : 0;
                if (token == generation) worker.postDelayed(this, running ? period : 1000);
            }
        });
    }

    private String display() {
        String state = wanted ? foreground ? "Ligado" : "Suspenso · última amostra" : "Pausado · última amostra";
        return state + "  ·  alvo " + hz + " Hz\n" + report + "\n"+activity.playerStateReport()+"\nÚltimo erro: " + lastError;
    }

    private void render() {
        if (detail != null) detail.setText(display());
        if (estusDetail != null) estusDetail.setText(estusCapture.summary()+"\n"+estusAssets);
        if (overlay != null) {
            if(estusCapture.active()) { overlay.setText(estusCapture.summary()+"\n"+EstusResearch.actionLine(report)); return; }
            String value = display();
            int end = value.indexOf("\nHeap guest");
            if (end < 0) end = value.indexOf("\nDiagnóstico:");
            overlay.setText(end >= 0 ? value.substring(0, end) : value);
        }
    }

    private void updateOverlay() {
        if (overlay != null && (!foreground || !pinned || closed || !activity.developerActive())) {
            activity.getWindowManager().removeViewImmediate(overlay);
            overlay = null;
        }
        if (overlay != null || !foreground || !pinned || closed || !activity.developerActive()) return;
        TextView view = EnhancedDialog.text(activity, "", 10, SettingsMenu.TEXT);
        view.setPadding(8, 4, 8, 4);
        view.setBackground(EnhancedDialog.shape(activity, 0xb0151413, 5, 0));
        WindowManager.LayoutParams lp = new WindowManager.LayoutParams(-2, -2,
                WindowManager.LayoutParams.TYPE_APPLICATION_PANEL, WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                | WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE, PixelFormat.TRANSLUCENT);
        lp.token = activity.getWindow().getDecorView().getWindowToken();
        lp.gravity = Gravity.CENTER_VERTICAL | Gravity.START;
        activity.getWindowManager().addView(view, lp);
        overlay = view;
    }

    void stopOfflineBot(){
        SettingsMenu.nativeWalkingEstus(0);
        if(activity.multiplayer().room!=null) { if(estusCapture.active()) pinned=false; estusCapture.stop(); cancelEstusScan(); updateOverlay(); }
        try {setMimic(false);if(mimicAttacks)SettingsMenu.nativePlayerMimicAttacks(false);
            if(mimicDefense)SettingsMenu.nativePlayerMimicDefense(false);} catch(RuntimeException|UnsatisfiedLinkError ignored){}
        mimicDraft=false;mimicAttacks=false;mimicDefense=false;
        if(mimicButton!=null)mimicButton.setText(mimicLabel());
        schedule();
    }
    void revokeDeveloper(){
        if (uiLab != null) uiLab.clear();
        wanted=false;pinned=false;
        estusCapture.clear();cancelEstusScan();estusAssets="RomFS ainda não verificado.";
        stopOfflineBot();
        updateOverlay();schedule();
        if(dialog!=null)dialog.dismiss();
    }

    void close() {
        closed = true;
        foreground(false);
        if (dialog != null) dialog.dismiss();
        if (thread != null) thread.quitSafely();
    }
}
