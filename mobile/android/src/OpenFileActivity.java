package org.kde.something;

import android.content.ContentResolver;
import android.content.Intent;
import android.util.Log;
import android.os.ParcelFileDescriptor;
import android.net.Uri;

import java.io.FileNotFoundException;

import org.qtproject.qt.android.bindings.QtActivity;

class FileClass
{
    public static native void openUri(String uri);
}

public class OpenFileActivity extends QtActivity
{

    public String contentUrlToFd(String url)
    {
        if (!ContentResolver.SCHEME_CONTENT.equals(Uri.parse(url).getScheme())) {
            return "";
        }

        try {
            ContentResolver resolver = getBaseContext().getContentResolver();
            ParcelFileDescriptor fdObject = resolver.openFileDescriptor(Uri.parse(url), "r");
            return fdObject == null ? "" : "fd:///" + fdObject.detachFd();
        } catch (FileNotFoundException | SecurityException e) {
            Log.e("Okular", "Cannot find file", e);
        }
        return "";
    }


    private void displayUri(Uri uri)
    {
        if (uri == null)
            return;

        if (!ContentResolver.SCHEME_CONTENT.equals(uri.getScheme()))
            return;
        FileClass.openUri(uri.toString());
    }

    public void handleViewIntent() {
        final Intent bundleIntent = getIntent();
        if (bundleIntent == null)
            return;

        final String action = bundleIntent.getAction();
        Log.v("Okular", "Starting action: " + action);
        if (Intent.ACTION_VIEW.equals(action)) {
            displayUri(bundleIntent.getData());
        }
    }
}
