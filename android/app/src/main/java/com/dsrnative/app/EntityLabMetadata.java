package com.dsrnative.app;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.*;

/** Read-only Entity Lab display metadata. The native spawn index is never changed. */
final class EntityLabMetadata {
    static final int UNKNOWN=0, COMMON=1, MINIBOSS=2, BOSS=3, OTHER=4;
    static final String[] CATEGORIES={"Não classificado","Inimigos comuns","Mini-bosses / fortes","Bosses","NPCs / outros"};
    static final class Npc {
        final int nameId,type,noRespawn;
        final String label;
        Npc(int nameId,int type,int noRespawn,String label){this.nameId=nameId;this.type=type;this.noRespawn=noRespawn;this.label=label;}
    }
    final Map<Integer,Npc> params=new HashMap<>();
    final Map<Integer,String> names=new HashMap<>();
    // map ID + original MSB EntityID; 0 indicates conflicting boss name IDs.
    final Map<Long,Integer> bossBars=new HashMap<>();
    static long key(int map,int entity){return ((long)map<<32)|(entity&0xffffffffL);}
    static int category(int npcType,boolean bossBar){
        if(bossBar||npcType==1)return BOSS;
        if(npcType==4)return MINIBOSS;
        if(npcType==0||npcType==5)return COMMON;
        if(npcType==2||npcType==3)return OTHER;
        return UNKNOWN;
    }
    // "Mini-boss" is not a universal engine category. In addition to native
    // strong enemies, treat known elite families as mini-bosses only when
    // their exact PARAM variant has the native non-reset flag.
    static boolean eliteFamily(String model){
        switch(model.toLowerCase(Locale.ROOT)){
            case "c2240":case "c2250":case "c2300":case "c2711":case "c2780":
            case "c2790":case "c2792":case "c2793":case "c2794":case "c2795":
            case "c3420":case "c3430":case "c3460":case "c3461":case "c3530":
            case "c4180":case "c5240":case "c5360":return true;
            default:return false;
        }
    }
    static boolean validName(String name){
        return name!=null&&!name.trim().isEmpty()&&!name.equalsIgnoreCase("?NpcName?")&&
               !name.matches("(?i)c[0-9]{4}(_[0-9]+)?")&&!name.matches("[0-9]+");
    }
    static final class Display {
        final String name,source;
        final int category;
        Display(String n,String s,int c){name=n;source=s;category=c;}
    }
    Display resolve(String model,int npc,int map,int entity,int nameId,int npcType,int noRespawn,String nativeName){
        Npc param=params.get(npc);
        if(param!=null){
            if(nameId<=0)nameId=param.nameId;
            if(npcType<0||npcType>5)npcType=param.type;
            if(noRespawn<0)noRespawn=param.noRespawn;
        }
        Integer bar=entity>0?bossBars.get(key(map,entity)):null;
        int category=category(npcType,bar!=null);
        if(category==COMMON&&noRespawn==1&&model!=null&&eliteFamily(model))category=MINIBOSS;
        String bossName=bar!=null&&bar>0?names.get(bar):null;
        if(validName(bossName))return new Display(bossName,"barra original",category);
        if(validName(nativeName))return new Display(nativeName,"nome do jogo",category);
        String fmg=nameId>0?names.get(nameId):null;
        if(validName(fmg))return new Display(fmg,"nome do jogo",category);
        // Model-based family identification is not a claim that all variants
        // have individual localized names. Keep the original PARAM label as a
        // searchable detail even when it is an internal/Japanese label.
        String family=family(model);
        if(validName(family)&&!model.equalsIgnoreCase("c0000"))return new Display(family,"modelo",category);
        if(param!=null&&validName(param.label))return new Display(param.label,"PARAM",category);
        if(validName(family))return new Display(family,"modelo",category);
        return new Display(model+" (sem nome registrado)","ID",category);
    }

    // Independently localized descriptive model-family identifiers, not game
    // text assets. Model associations checked against the DS1 character index:
    // https://soulsmodding.com/doku.php?id=ds1-refmat:character-list
    // Reference index CC BY-SA 4.0; this adapted metadata table is CC BY-SA 4.0.
    // Exact names from the installed game's FMG always take precedence.
    static String family(String model){
        if(model==null)return "";
        switch(model.toLowerCase(Locale.ROOT)){
            case "c0000":return "Humano / NPC";
            case "c1200":return "Rato";
            case "c1201":return "Rato pequeno";
            case "c1202":return "Rato gigante";
            case "c1203":return "Rato da neve";
            case "c2060":return "Ghoul infestado";
            case "c2210":return "Fantasma invisível";
            case "c2230":return "Stray Demon";
            case "c2231":return "Demon Firesage";
            case "c2232":return "Asylum Demon";
            case "c2240":return "Capra Demon";
            case "c2250":return "Taurus Demon";
            case "c2260":return "Demônio alado";
            case "c2270":return "Cogumelo adulto";
            case "c2280":return "Cogumelo jovem";
            case "c2290":return "Prisioneiro acorrentado (protótipo)";
            case "c2300":return "Titanite Demon";
            case "c2310":return "Demônio corvo";
            case "c2320":return "Iron Golem";
            case "c2330":return "Folhagem demoníaca";
            case "c2360":return "Smough";
            case "c2370":return "Channeler";
            case "c2380":return "Cavaleiro de pedra";
            case "c2390":return "Darkwraith";
            case "c2400":return "Guardião da pintura";
            case "c2410":return "Cavaleiro de prata";
            case "c2430":return "Estátua demoníaca";
            case "c2500":return "Hollow";
            case "c2510":return "Mercador morto-vivo";
            case "c2520":return "Ladrão Hollow";
            case "c2530":return "Atirador de zarabatana";
            case "c2540":return "Hollow de armadura";
            case "c2550":return "Soldado morto-vivo";
            case "c2560":return "Cavaleiro de Balder";
            case "c2570":return "Cavaleiro de Berenike";
            case "c2590":case "c2591":return "Chester (protótipo)";
            case "c2600":return "Beatrice (protótipo)";
            case "c2640":return "Andre de Astora";
            case "c2650":return "Necromante";
            case "c2660":return "Açougueiro";
            case "c2670":return "Fantasma";
            case "c2680":return "Banshee";
            case "c2690":return "Homem-serpente guerreiro";
            case "c2700":return "Homem-serpente mago";
            case "c2710":return "Golem de cristal";
            case "c2711":return "Golem dourado de cristal";
            case "c2730":return "Priscilla";
            case "c2731":return "Cauda de Priscilla";
            case "c2750":return "Anastacia de Astora";
            case "c2780":return "Mimic";
            case "c2790":return "Cavaleiro negro";
            case "c2791":return "Fantasma de cavaleiro negro";
            case "c2792":return "Cavaleiro negro (espada)";
            case "c2793":return "Cavaleiro negro (espadão)";
            case "c2794":return "Cavaleiro negro (machado)";
            case "c2795":return "Cavaleiro negro (alabarda)";
            case "c2800":return "Morto-vivo cristalizado";
            case "c2810":return "Bárbaro infestado (clava)";
            case "c2811":return "Bárbaro infestado (rocha)";
            case "c2820":return "Hollow com garras (protótipo)";
            case "c2830":return "Phalanx";
            case "c2840":return "Zumbi inchado";
            case "c2860":return "Gigante";
            case "c2870":return "Sentinela";
            case "c2900":return "Esqueleto";
            case "c2910":return "Esqueleto gigante";
            case "c2920":return "Vamos";
            case "c2930":return "Esqueleto roda";
            case "c2940":return "Esqueleto bebê";
            case "c2950":return "Fera esquelética";
            case "c2960":return "Torre de ossos";
            case "c3090":return "Mosquito gigante";
            case "c3110":return "Lagarto de cristal (protótipo)";
            case "c3200":return "Limo";
            case "c3210":return "Portador de ovos";
            case "c3220":return "Larva parasita";
            case "c3230":return "Moonlight Butterfly";
            case "c3240":return "Chaos Eater";
            case "c3250":return "Concha devoradora";
            case "c3270":return "Basilisco";
            case "c3290":return "Ohmushi";
            case "c3300":return "Lagarto de cristal";
            case "c3320":return "Pinwheel";
            case "c3330":return "Pisaca";
            case "c3340":return "Cão morto-vivo";
            case "c3341":return "Cão flamejante";
            case "c3350":return "Árvore possuída";
            case "c3370":return "Lagarto arbóreo";
            case "c3380":return "Sanguessuga gigante";
            case "c3390":return "Verme escavador";
            case "c3400":return "Aranha do pântano";
            case "c3410":return "Raia-sapo";
            case "c3420":return "Dragão morto-vivo";
            case "c3421":return "Demônio saltador";
            case "c3422":return "Asa de dragão morto-vivo";
            case "c3430":return "Hellkite Drake";
            case "c3431":return "Cauda do Hellkite";
            case "c3440":return "Kalameet (protótipo)";
            case "c3450":return "Dragão de pedra";
            case "c3451":return "Cauda de dragão eterno";
            case "c3460":return "Javali de armadura";
            case "c3461":return "Javali de armadura reforçada";
            case "c3470":return "Sanctuary Guardian (protótipo)";
            case "c3471":return "Sanctuary Guardian";
            case "c3472":return "Cauda do Sanctuary Guardian";
            case "c3480":return "Inseto do caos";
            case "c3490":return "Vagrant (benigno)";
            case "c3491":return "Vagrant (hostil)";
            case "c3500":return "Massa de almas";
            case "c3501":return "Caveira explosiva";
            case "c3510":case "c3511":return "Corvo de transporte";
            case "c3520":return "Drake";
            case "c3530":return "Hidra";
            case "c3531":return "Cabeça de hidra";
            case "c4090":return "Marvelous Chester";
            case "c4091":case "c4095":return "Chester (variante)";
            case "c4100":return "Artorias";
            case "c4110":return "Hawkeye Gough";
            case "c4120":return "Guardião de pedra";
            case "c4130":return "Espantalho";
            case "c4140":return "Elizabeth";
            case "c4150":return "Bloathead";
            case "c4160":return "Bloathead feiticeiro";
            case "c4170":return "Fantasma de humanidade (pequeno)";
            case "c4171":return "Fantasma de humanidade (médio)";
            case "c4172":return "Fantasma de humanidade (grande)";
            case "c4180":return "Prisioneiro acorrentado";
            case "c4190":return "Cão de Oolacile";
            case "c4500":return "Manus";
            case "c4510":return "Kalameet";
            case "c4511":return "Cauda de Kalameet";
            case "c4520":return "Sif jovem";
            case "c4530":case "c4531":return "Alvina jovem";
            case "c5200":return "Centipede Demon";
            case "c5201":return "Braço do Centipede Demon";
            case "c5202":return "Cauda do Centipede Demon";
            case "c5210":return "Sif";
            case "c5220":return "Nito";
            case "c5230":case "c5231":return "Bed of Chaos (árvore)";
            case "c5240":return "Parasita de parede";
            case "c5250":return "Ceaseless Discharge";
            case "c5260":return "Gaping Dragon";
            case "c5261":return "Cauda do Gaping Dragon";
            case "c5270":return "Ornstein";
            case "c5271":return "Ornstein (fortalecido)";
            case "c5280":return "Quelaag";
            case "c5290":return "Seath";
            case "c5291":return "Cauda de Seath";
            case "c5300":return "King Jar Eel";
            case "c5310":return "Gwynevere";
            case "c5320":return "Gwyndolin";
            case "c5330":return "Frampt / Kaathe";
            case "c5340":return "Fair Lady";
            case "c5350":return "Gárgula do sino";
            case "c5351":return "Gárgula elétrica";
            case "c5352":case "c5353":return "Cauda de gárgula";
            case "c5360":return "Felino gigante";
            case "c5361":case "c5362":return "Alvina";
            case "c5370":return "Gwyn";
            case "c5390":return "Four Kings";
            case "c5400":return "Bed of Chaos (fogo)";
            case "c5401":return "Bed of Chaos (verme)";
            case "c9990":return "Cavaleiro de armadura estriada";
            default:return "";
        }
    }

    private static boolean fits(long off,long size,long end){return off>=0&&size>=0&&off<=end&&size<=end-off;}
    private static void addBar(Map<Integer,Integer> out,ByteBuffer b){
        int entity=b.getInt(4),slot=b.getShort(8),name=b.getShort(10);
        if(b.get(0)!=1||entity<=0||slot<0||slot>1||name<=0)return;
        out.merge(entity,name,(a,c)->a.equals(c)?a:0);
    }
    /** Verified DS1 EMEVD 2003[11] (sbyte, int, short, short).
     * Direct literal bars and one-level non-parameterized InitEvent calls.
     * Reject malformed ranges and unresolved substitutions rather than guess.
     */
    static Map<Integer,Integer> readBossBars(byte[] data){
        Map<Integer,Integer> out=new HashMap<>();
        if(data==null||data.length<84||data.length>48*1024*1024||data[0]!='E'||data[1]!='V'||data[2]!='D'||data[3]!=0||
           (data[4]!=0&&data[4]!=1)||data[5]!=0||data[6]!=0||data[7]!=0)return out;
        ByteBuffer b=ByteBuffer.wrap(data).order(data[4]==1?ByteOrder.BIG_ENDIAN:ByteOrder.LITTLE_ENDIAN);
        int size=b.getInt(12),ec=b.getInt(16),eo=b.getInt(20),ic=b.getInt(24),io=b.getInt(28),
            pc=b.getInt(48),po=b.getInt(52),al=b.getInt(64),ao=b.getInt(68);
        if(b.getInt(8)!=0xcc||size<84||size>data.length||ec<0||ec>100000||ic<0||ic>500000||pc<0||pc>500000||
           eo<84||io<84||po<84||ao<84||!fits(eo,28L*ec,size)||!fits(io,24L*ic,size)||
           !fits(po,20L*pc,size)||!fits(ao,al,size))return out;
        Map<Integer,List<int[]>> calls=new HashMap<>();
        List<int[]> pending=new ArrayList<>(); // event ID, argument position, parameter records
        long totalI=0,totalP=0;
        for(int i=0;i<ec;i++){
            int p=eo+28*i,event=b.getInt(p),n=b.getInt(p+4),off=b.getInt(p+8),pn=b.getInt(p+12),pOff=b.getInt(p+16);
            if(n<0||pn<0||(totalI+=n)>ic||(totalP+=pn)>pc||
               (n>0&&(!fits(off,24L*n,24L*ic)||off%24!=0))||
               (pn>0&&(!fits(pOff,20L*pn,20L*pc)||pOff%20!=0)))return Collections.emptyMap();
            Map<Integer,List<Integer>> params=new HashMap<>();
            for(int k=0;k<pn;k++){
                int q=po+pOff+20*k,idx=b.getInt(q),target=b.getInt(q+4),src=b.getInt(q+8),len=b.getInt(q+12);
                if(idx<0||idx>=n||target<0||src<0||len<=0||len>al)return Collections.emptyMap();
                params.computeIfAbsent(idx,x->new ArrayList<>()).add(q);
            }
            for(int j=0;j<n;j++){
                int q=io+off+24*j,bank=b.getInt(q),op=b.getInt(q+4),len=b.getInt(q+8),arg=b.getInt(q+12);
                if(!fits(arg,len,al))continue;
                int pos=ao+arg;
                List<Integer> pp=params.get(j);
                if(bank==2003&&op==11&&len==12){
                    if(pp==null)addBar(out,ByteBuffer.wrap(data,pos,12).slice().order(b.order()));
                    else if(pp.size()<=12&&pending.size()<4096){
                        int[] d=new int[2+pp.size()];d[0]=event;d[1]=pos;
                        for(int k=0;k<pp.size();k++)d[2+k]=pp.get(k);
                        pending.add(d);
                    }
                }else if(bank==2000&&op==0&&len>=8&&pp==null){
                    List<int[]> byEvent=calls.computeIfAbsent(b.getInt(pos+4),x->new ArrayList<>());
                    if(byEvent.size()<4096)byEvent.add(new int[]{pos+8,len-8});
                }
            }
        }
        if(totalI!=ic||totalP!=pc)return Collections.emptyMap();
        int budget=100000;
        for(int[] d:pending){
            List<int[]> matches=calls.get(d[0]);if(matches==null)continue;
            for(int[] call:matches){
                if(--budget<0)return out;
                byte[] args=Arrays.copyOfRange(data,d[1],d[1]+12);
                boolean valid=true;
                int mask=0;
                for(int k=2;k<d.length;k++){
                    int p=d[k],target=b.getInt(p+4),src=b.getInt(p+8),len=b.getInt(p+12);
                    if(!fits(target,len,12)||!fits(src,len,call[1])){valid=false;break;}
                    int bits=((1<<len)-1)<<target;
                    if((mask&bits)!=0){valid=false;break;}
                    mask|=bits;System.arraycopy(data,call[0]+src,args,target,len);
                }
                if(valid)addBar(out,ByteBuffer.wrap(args).order(b.order()));
            }
        }
        return out;
    }
}
