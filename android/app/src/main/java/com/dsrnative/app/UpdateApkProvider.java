package com.dsrnative.app;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileNotFoundException;

/** Grants the system installer read-only access to exactly the verified cached APK. */
public final class UpdateApkProvider extends ContentProvider {
    static File file(android.content.Context c){return new File(new File(c.getCacheDir(),"reforged-updates"),"update.apk");}
    static Uri uri(android.content.Context c){return Uri.parse("content://"+c.getPackageName()+".updates/apk");}
    @Override public boolean onCreate(){return true;}
    private void check(Uri u){if(getContext()==null||!uri(getContext()).equals(u))throw new SecurityException("Unknown APK URI");}
    @Override public String getType(Uri u){check(u);return "application/vnd.android.package-archive";}
    @Override public ParcelFileDescriptor openFile(Uri u,String mode)throws FileNotFoundException{
        check(u);if(!"r".equals(mode))throw new FileNotFoundException("Read only");
        return ParcelFileDescriptor.open(file(getContext()),ParcelFileDescriptor.MODE_READ_ONLY);
    }
    @Override public Cursor query(Uri u,String[] projection,String selection,String[] args,String sort){
        check(u);String[] columns=projection==null?new String[]{OpenableColumns.DISPLAY_NAME,OpenableColumns.SIZE}:projection;
        MatrixCursor c=new MatrixCursor(columns);Object[] row=new Object[columns.length];
        for(int i=0;i<columns.length;i++){
            if(OpenableColumns.DISPLAY_NAME.equals(columns[i]))row[i]="Dark-Souls-Reforged-Mobile.apk";
            else if(OpenableColumns.SIZE.equals(columns[i]))row[i]=file(getContext()).length();
        }
        c.addRow(row);return c;
    }
    @Override public Uri insert(Uri u,ContentValues v){throw new UnsupportedOperationException();}
    @Override public int update(Uri u,ContentValues v,String s,String[] a){throw new UnsupportedOperationException();}
    @Override public int delete(Uri u,String s,String[] a){throw new UnsupportedOperationException();}
}
