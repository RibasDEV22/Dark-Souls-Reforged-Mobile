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
import java.util.Map;
import java.util.Collections;
import java.util.Comparator;
import java.text.Normalizer;
import java.io.File;

/** Developer-only offline native entity constructor. A successful queue is not a completed spawn. */
final class EntityLab {
    private static final int DEFEAT_ALL=1,CLEAR_ALL=2;
    private static final int[] TEAMS={-1,1,13,0,6,-2};
    private static final String[] TEAM_NAMES={"Padrão do inimigo","Amigável ao host/aliados","Hostil aos jogadores","Neutro","Inimigo padrão","Hostil aos inimigos (aliado)"};
    private final GameActivity activity;
    private final Handler handler=new Handler(Looper.getMainLooper());
    private EnhancedDialog dialog;
    private TextView status, count, spawn;
    private Spinner catalog, team;
    private EditText search;
    private SeekBar distance;
    private final ArrayList<Row> rows=new ArrayList<>(),filtered=new ArrayList<>();
    private String lastCatalog="";
    private String labelsPath="";
    private boolean labelsLoading;
    private Map<Integer,String> labels=Collections.emptyMap();
    private static String normalize(String s){
        return Normalizer.normalize(s,Normalizer.Form.NFD).replaceAll("\\p{M}+","").toLowerCase(Locale.ROOT);
    }
    private int chosen=-1;
    private static final class Row {
        final int index;
        final String text,search,name;
        Row(int i,String title,String details,boolean named){
            index=i;name=named?title:"";text=title+" | "+details;search=normalize(text);
        }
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
        body.addView(EnhancedDialog.text(activity,"Teste experimental offline. Use um save descartável. Até 4 inimigos simultâneos. As vagas retornam após a remoção nativa; IA e ciclo de vida continuam nativos. Recarregue o mapa antes de entrar online.",12,0xFFFFB49C));
        status=EnhancedDialog.text(activity,"",13,SettingsMenu.TEXT);body.addView(status);
        button(body,"Preparar catálogo / reservar slots",()->{
            if(!allowed())return;
            if(SettingsMenu.nativeEntityLabPrepare()){
                toast("Volte ao jogo para indexar. Se não houver reserva, faça uma recarga completa da região.");
                close();
            }else toast("Runtime indisponível ou sessão online.");
        });
        body.addView(EnhancedDialog.text(activity,"Inimigo / variante",14,SettingsMenu.TEXT));
        search=new EditText(activity);search.setSingleLine(true);search.setHint("Pesquisar nome, modelo, NpcParam, mapa...");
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
        button(body,"Matar todos",()->batch(DEFEAT_ALL));
        button(body,"Liberar espaço (remover todos)",()->batch(CLEAR_ALL));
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
        dialog.setOnDismissListener(d->{dialog=null;handler.removeCallbacks(poll);});
        dialog.show();loadLabels();refresh(true);handler.postDelayed(poll,1000);
    }
    private void batch(int action){
        if(!allowed()){toast("Entity Lab disponível somente offline.");return;}
        if(SettingsMenu.nativeEntityLabBatch(action)){
            toast(action==CLEAR_ALL?"Remoção solicitada. Volte ao jogo para liberar as vagas.":"Derrota solicitada. Volte ao jogo.");
            close();
        }else{
            toast("Ação recusada: verifique preparo, sessão e relatório.");refresh(false);
        }
    }
    private final Runnable poll=new Runnable(){
        public void run(){if(dialog==null)return;if(!allowed()){close();return;}refresh(false);handler.postDelayed(this,1000);}
    };
    private void loadLabels(){
        String path=SettingsMenu.itemGameDirectory();
        if(path==null||path.isEmpty()||path.equals(labelsPath)||labelsLoading)return;
        labelsLoading=true;
        new Thread(()->{
            Map<Integer,String> result;
            try{result=new GameItemArchive(new File(path)).npcParamLabels();}
            catch(RuntimeException e){result=Collections.emptyMap();}
            final Map<Integer,String> ready=result;
            handler.post(()->{
                labelsLoading=false;labelsPath=path;labels=ready;
                lastCatalog="";if(dialog!=null)refresh(true);
            });
        },"EntityLab-Names").start();
    }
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
                        String[] a=line.split("\t",-1);
                        if(a.length!=7&&a.length!=9)continue;
                        try{
                            String original=a.length==9?a[7]:"";
                            String label=labels.get(Integer.parseInt(a[2]));
                            String title=!original.isEmpty()?original:(label!=null&&!label.isEmpty()?label+" (PARAM)":a[1]+" (sem nome registrado)");
                            String details=a[1]+" · "+a[6]+" | NPC "+a[2]+" | Think "+a[3]+
                                ("-1".equals(a[4])||"0".equals(a[4])?"":" | Human "+a[4])+" | "+a[5]+
                                (a.length==9&&!"-1".equals(a[8])?" | NameID "+a[8]:"");
                            rows.add(new Row(Integer.parseInt(a[0]),title,details,!original.isEmpty()||label!=null));
                        }
                        catch(NumberFormatException ignored){}
                    }
                    rows.sort(Comparator.comparing((Row r)->r.name.isEmpty()).thenComparing(r->normalize(r.name)).thenComparingInt(r->r.index));
                }
                filter();
            }
        }catch(RuntimeException|UnsatisfiedLinkError error){status.setText("Entity Lab indisponível neste executável.");spawn.setEnabled(false);}
    }
    private void filter(){
        String q=normalize(search.getText().toString().trim());
        int old=catalog.getSelectedItemPosition();
        if(old>=0&&old<filtered.size())chosen=filtered.get(old).index;
        filtered.clear();ArrayList<String> names=new ArrayList<>();int selected=0,total=0;
        for(Row row:rows)if(matches(row.search,q)){
            total++;if(filtered.size()>=500)continue;
            if(row.index==chosen)selected=filtered.size();filtered.add(row);names.add(row.text);
        }
        ArrayAdapter<String> adapter=new ArrayAdapter<>(activity,android.R.layout.simple_spinner_item,names);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);catalog.setAdapter(adapter);
        if(!names.isEmpty())catalog.setSelection(selected);
        count.setText(total+" variantes encontradas / "+rows.size()+" no catálogo"+(total>500?" · refine a pesquisa (500 visíveis)":""));
        spawn.setEnabled(!filtered.isEmpty());
    }
    private static boolean matches(String text,String query){
        for(String term:query.split("\\s+"))if(!text.contains(term))return false;return true;
    }
    void close(){handler.removeCallbacks(poll);if(dialog!=null)dialog.dismiss();}
    private void toast(String text){Toast.makeText(activity,text,Toast.LENGTH_LONG).show();}
}
