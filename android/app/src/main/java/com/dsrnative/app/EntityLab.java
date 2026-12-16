package com.dsrnative.app;

import android.os.Handler;
import android.os.Looper;
import android.text.Editable;
import android.text.TextWatcher;
import android.widget.ArrayAdapter;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.Toast;
import java.util.ArrayList;
import java.util.Locale;

/** Developer-only offline native entity constructor. A successful queue is not a completed spawn. */
final class EntityLab {
    private static final int[] TEAMS={-1,1,13,0,6};
    private static final String[] TEAM_NAMES={"Padrão do inimigo","Amigável ao host/aliados","Hostil aos jogadores","Neutro","Inimigo padrão"};
    private final GameActivity activity;
    private final Handler handler=new Handler(Looper.getMainLooper());
    private EnhancedDialog dialog;
    private TextView status, count, spawn;
    private Spinner catalog, team;
    private EditText search;
    private SeekBar distance;
    private final ArrayList<Row> rows=new ArrayList<>(),filtered=new ArrayList<>();
    private String lastCatalog="";
    private int chosen=-1;
    private static final class Row {
        final int index;
        final String text,search;
        Row(int i,String t){index=i;text=t;search=t.toLowerCase(Locale.ROOT);}
    }
    EntityLab(GameActivity activity){this.activity=activity;}
    private boolean allowed(){return activity.developerActive()&&activity.multiplayer().room==null;}
    private TextView button(LinearLayout body,String title,Runnable action){
        TextView result=EnhancedDialog.action(activity,title,"Spawn Entity".equals(title));
        int pad=(int)(12*activity.getResources().getDisplayMetrics().density);
        result.setPadding(pad,pad,pad,pad);
        LinearLayout.LayoutParams layout=new LinearLayout.LayoutParams(-1,-2);
        layout.setMargins(0,pad/3,0,pad/3);body.addView(result,layout);
        result.setClickable(true);result.setOnClickListener(v->action.run());return result;
    }
    void open(){
        if(dialog!=null||!allowed()){toast("Entity Lab disponível somente offline, com modo desenvolvedor.");return;}
        SettingsMenu.refreshDeveloperAccess(activity);
        LinearLayout body=new LinearLayout(activity);body.setOrientation(LinearLayout.VERTICAL);
        body.addView(EnhancedDialog.text(activity,"Teste experimental offline. Use um save descartável. Inimigos novos são criados pelo jogo; IA e ciclo de vida continuam nativos. Recarregue o mapa antes de entrar online.",12,0xFFFFB49C));
        status=EnhancedDialog.text(activity,"",13,SettingsMenu.TEXT);body.addView(status);
        button(body,"Preparar catálogo / reservar slots",()->{
            if(!allowed())return;
            if(SettingsMenu.nativeEntityLabPrepare()){
                toast("Volte ao jogo para indexar. Mude de região/recarregue o mapa para reservar slots.");
                close();
            }else toast("Runtime indisponível ou sessão online.");
        });
        body.addView(EnhancedDialog.text(activity,"Inimigo / variante",14,SettingsMenu.TEXT));
        search=new EditText(activity);search.setSingleLine(true);search.setHint("Pesquisar modelo, NpcParam, mapa...");
        search.setTextColor(SettingsMenu.TEXT);search.setHintTextColor(0xFF969DA5);body.addView(search);
        catalog=new Spinner(activity);body.addView(catalog);
        count=EnhancedDialog.text(activity,"",12,SettingsMenu.TEXT);body.addView(count);
        body.addView(EnhancedDialog.text(activity,"Facção",14,SettingsMenu.TEXT));
        team=new Spinner(activity);ArrayAdapter<String> teams=new ArrayAdapter<>(activity,android.R.layout.simple_spinner_item,TEAM_NAMES);
        teams.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);team.setAdapter(teams);body.addView(team);
        TextView range=EnhancedDialog.text(activity,"Distância: 3 m",14,SettingsMenu.TEXT);body.addView(range);
        distance=new SeekBar(activity);distance.setMax(18);distance.setProgress(4);body.addView(distance);
        distance.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){
            public void onProgressChanged(SeekBar bar,int value,boolean user){range.setText(String.format(Locale.ROOT,"Distância: %.1f m",1+value*.5f));}
            public void onStartTrackingTouch(SeekBar bar){}
            public void onStopTrackingTouch(SeekBar bar){}
        });
        spawn=button(body,"Spawn Entity",()->{
            if(!allowed()){toast("Saia da sessão online.");return;}
            int i=catalog.getSelectedItemPosition(),t=team.getSelectedItemPosition();
            if(i<0||i>=filtered.size()||t<0||t>=TEAMS.length){toast("Selecione uma variante do catálogo.");return;}
            chosen=filtered.get(i).index;
            if(SettingsMenu.nativeEntityLabSpawn(chosen,TEAMS[t],100+distance.getProgress()*50)){
                toast("Spawn enfileirado. Reabra o Lab para consultar o resultado.");close();
            }else toast("Spawn recusado: verifique preparo, catálogo e solicitação anterior.");
        });
        button(body,"Atualizar catálogo / relatório",()->refresh(true));
        button(body,"Copiar resultado",()->{
            android.content.ClipboardManager clipboard=(android.content.ClipboardManager)activity.getSystemService(android.content.Context.CLIPBOARD_SERVICE);
            if(clipboard!=null)clipboard.setPrimaryClip(android.content.ClipData.newPlainText("Entity Lab",SettingsMenu.nativeEntityLabStatus()));
        });
        search.addTextChangedListener(new TextWatcher(){
            public void beforeTextChanged(CharSequence s,int start,int c,int a){}
            public void onTextChanged(CharSequence s,int start,int before,int c){filter();}
            public void afterTextChanged(Editable e){}
        });
        dialog=new EnhancedDialog.Builder(activity).setTitle("Entity Lab").setView(body)
                .setPositiveButton("Voltar ao jogo",null).create();
        dialog.setOnDismissListener(d->{dialog=null;handler.removeCallbacksAndMessages(null);});
        dialog.show();refresh(true);handler.postDelayed(poll,1000);
    }
    private final Runnable poll=new Runnable(){
        public void run(){if(dialog==null)return;if(!allowed()){close();return;}refresh(false);handler.postDelayed(this,1000);}
    };
    private void refresh(boolean catalogToo){
        if(dialog==null||!allowed())return;
        try{
            status.setText(SettingsMenu.nativeEntityLabStatus());
            if(catalogToo){
                String raw=SettingsMenu.nativeEntityLabCatalog();
                if(raw==null)raw="";
                if(!raw.equals(lastCatalog)||rows.isEmpty()){
                    lastCatalog=raw;rows.clear();
                    for(String line:raw.split("\n")){
                        String[] a=line.split("\t",7);
                        if(a.length!=7)continue;
                        try{rows.add(new Row(Integer.parseInt(a[0]),a[1]+" · "+a[6]+" | NPC "+a[2]+" | Think "+a[3]+
                            ("-1".equals(a[4])||"0".equals(a[4])?"":" | Human "+a[4])+" | "+a[5]));}
                        catch(NumberFormatException ignored){}
                    }
                }
                filter();
            }
        }catch(RuntimeException|UnsatisfiedLinkError error){status.setText("Entity Lab indisponível neste executável.");spawn.setEnabled(false);}
    }
    private void filter(){
        String q=search.getText().toString().trim().toLowerCase(Locale.ROOT);
        int old=catalog.getSelectedItemPosition();
        if(old>=0&&old<filtered.size())chosen=filtered.get(old).index;
        filtered.clear();ArrayList<String> names=new ArrayList<>();int selected=0,total=0;
        for(Row row:rows)if(row.search.contains(q)){
            total++;if(filtered.size()>=500)continue;
            if(row.index==chosen)selected=filtered.size();filtered.add(row);names.add(row.text);
        }
        ArrayAdapter<String> adapter=new ArrayAdapter<>(activity,android.R.layout.simple_spinner_item,names);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);catalog.setAdapter(adapter);
        if(!names.isEmpty())catalog.setSelection(selected);
        count.setText(total+" variantes encontradas / "+rows.size()+" no catálogo"+(total>500?" · refine a pesquisa (500 visíveis)":""));
        spawn.setEnabled(!filtered.isEmpty());
    }
    void close(){handler.removeCallbacksAndMessages(null);if(dialog!=null)dialog.dismiss();}
    private void toast(String text){Toast.makeText(activity,text,Toast.LENGTH_LONG).show();}
}
