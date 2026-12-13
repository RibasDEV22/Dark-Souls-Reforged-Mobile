package com.dsrnative.app;
import java.io.*;
import java.nio.*;
import java.nio.file.*;

public final class EstusResearchTest {
    private static void check(boolean ok){if(!ok)throw new AssertionError();}
    public static void main(String[] args)throws Exception{
        EstusResearch.Capture c=new EstusResearch.Capture();
        c.add(1,"ignored");check(c.report().contains("0/120"));
        c.start("escada");
        c.add(10,"prefix\nEnhanced Estus (somente leitura): ladderRaw=0x6\nother");
        c.add(20,"missing");
        check(c.report().contains("0 ms | ladderRaw=0x6"));
        check(c.report().contains("10 ms | Contexto nativo indisponível"));
        check(!c.report().contains("other"));
        check(c.summary().contains("válidas: 1"));
        check(EstusResearch.actionLine("Enhanced Estus (somente leitura): ladderRaw=0x6\nEnhanced Estus frame: ladderRaw=0x7").equals("ladderRaw=0x7 · fonte=frame"));
        check(EstusResearch.actionLine("Perfil: build sem perfil\nCadeia: falha na leitura do slot do gerenciador").contains("falha na leitura do slot"));
        check(EstusResearch.actionLine("Enhanced Estus frame: jogador local não validado").contains("jogador local não validado"));
        for(int i=0;i<130;i++)c.add(30+i,"sample");
        check(!c.active()&&c.summary().contains("120/120"));
        c.clear();check(!c.report().contains("ladderRaw"));
        Path dir=Files.createTempDirectory("estus-test");
        try{
            ByteBuffer b=ByteBuffer.allocate(64).order(ByteOrder.LITTLE_ENDIAN);
            b.putInt(0,0x35444842);b.put(4,(byte)255);b.putInt(8,1);b.putInt(16,1);b.putLong(24,32);
            b.putInt(32,1);b.putLong(40,48);b.putInt(48,EstusResearch.hash("chr/c0000.esd.dcx"));b.putInt(52,8);b.putLong(56,0);
            Files.write(dir.resolve("dvdbnd3.bhd5"),b.array());Files.write(dir.resolve("dvdbnd3.bdt"),new byte[8]);
            check(EstusResearch.assets(dir.toFile()).contains("Hash em dvdbnd3: chr/c0000.esd.dcx"));
            b.putLong(56,9);Files.write(dir.resolve("dvdbnd3.bhd5"),b.array());
            check(!EstusResearch.assets(dir.toFile()).contains("Hash em dvdbnd3:"));
            b.putInt(32,Integer.MAX_VALUE);Files.write(dir.resolve("dvdbnd3.bhd5"),b.array());
            check(EstusResearch.assets(dir.toFile()).contains("índice inválido"));
        }finally{try(java.util.stream.Stream<Path> files=Files.walk(dir)){for(Path p:(Iterable<Path>)files.sorted(java.util.Comparator.reverseOrder())::iterator)Files.deleteIfExists(p);}}
        byte[] esd=new byte[64];esd[0]='f';esd[1]='S';esd[2]='S';esd[3]='L';
        check(EstusResearch.decodeEsd(esd)==esd);
        esd[0]='X';check(EstusResearch.decodeEsd(esd)==null);
        check(EstusResearch.decodeEsd(new byte[4])==null);
        System.out.println("EstusResearchTest OK");
    }
}
