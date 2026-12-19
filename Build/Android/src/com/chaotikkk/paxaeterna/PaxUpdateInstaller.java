package com.chaotikkk.paxaeterna;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.content.pm.SigningInfo;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;

import androidx.core.content.FileProvider;

import java.io.File;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/** Verifies a downloaded Pax APK against this installation and opens the Android installer. */
public final class PaxUpdateInstaller
{
    private static final String APK_MIME = "application/vnd.android.package-archive";

    private PaxUpdateInstaller() {}

    private static List<String> certificateDigests(SigningInfo info)
    {
        List<String> digests = new ArrayList<>();
        if (info == null) { return digests; }
        Signature[] signatures = info.hasMultipleSigners()
            ? info.getApkContentsSigners() : info.getSigningCertificateHistory();
        if (signatures == null) { return digests; }
        try
        {
            MessageDigest sha = MessageDigest.getInstance("SHA-256");
            for (Signature signature : signatures)
            {
                byte[] hash = sha.digest(signature.toByteArray());
                StringBuilder hex = new StringBuilder(hash.length * 2);
                for (byte value : hash) { hex.append(String.format("%02x", value & 0xff)); }
                digests.add(hex.toString());
            }
        }
        catch (Exception ignored)
        {
            digests.clear();
        }
        return digests;
    }

    private static List<String> archiveDigests(PackageInfo archive)
    {
        List<String> digests = new ArrayList<>();
        if (archive == null) { return digests; }
        Signature[] signatures = null;
        if (archive.signingInfo != null)
        {
            signatures = archive.signingInfo.hasMultipleSigners()
                ? archive.signingInfo.getApkContentsSigners()
                : archive.signingInfo.getSigningCertificateHistory();
        }
        else if (archive.signatures != null)
        {
            signatures = archive.signatures;
        }
        if (signatures == null) { return digests; }
        try
        {
            MessageDigest sha = MessageDigest.getInstance("SHA-256");
            for (Signature signature : signatures)
            {
                byte[] hash = sha.digest(signature.toByteArray());
                StringBuilder hex = new StringBuilder(hash.length * 2);
                for (byte value : hash) { hex.append(String.format("%02x", value & 0xff)); }
                digests.add(hex.toString());
            }
        }
        catch (Exception ignored)
        {
            digests.clear();
        }
        return digests;
    }

    public static String verifyAndInstall(Context context, String apkPath, String authority, long expectedVersionCode)
    {
        try
        {
            File apk = new File(apkPath);
            if (!apk.isFile() || !apk.canRead() || apk.length() <= 0)
            {
                return "INVALID_ARCHIVE";
            }
            PackageManager manager = context.getPackageManager();
            PackageInfo archive = manager.getPackageArchiveInfo(apkPath,
                PackageManager.GET_SIGNING_CERTIFICATES | PackageManager.GET_SIGNATURES);
            if (archive == null)
            {
                return "INVALID_ARCHIVE";
            }
            if (!context.getPackageName().equals(archive.packageName))
            {
                return "PACKAGE_MISMATCH";
            }
            long archiveCode = archive.getLongVersionCode();
            PackageInfo current = manager.getPackageInfo(context.getPackageName(), 0);
            if (archiveCode != expectedVersionCode || archiveCode <= current.getLongVersionCode())
            {
                return "VERSION_MISMATCH";
            }
            List<String> archiveHashes = archiveDigests(archive);
            List<String> currentHashes = certificateDigests(current.signingInfo);
            Collections.sort(archiveHashes);
            Collections.sort(currentHashes);
            if (archiveHashes.isEmpty() || currentHashes.isEmpty()
                || !currentHashes.containsAll(archiveHashes))
            {
                return "SIGNATURE_MISMATCH";
            }
            File root = context.getExternalFilesDir(null);
            if (root == null) { root = context.getFilesDir(); }
            if (root == null) { return "NO_PROVIDER"; }
            String canonicalRoot = root.getCanonicalPath();
            String canonicalApk = apk.getCanonicalPath();
            if (!canonicalApk.startsWith(canonicalRoot + File.separator))
            {
                return "NO_PROVIDER";
            }
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                && !context.getPackageManager().canRequestPackageInstalls())
            {
                Intent settings = new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    Uri.parse("package:" + context.getPackageName()));
                settings.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                context.startActivity(settings);
                return "PERMISSION_REQUIRED";
            }
            Uri uri;
            try
            {
                uri = FileProvider.getUriForFile(context, authority, apk);
            }
            catch (Exception providerError)
            {
                return "NO_PROVIDER";
            }
            Intent install = new Intent(Intent.ACTION_VIEW);
            install.setDataAndType(uri, APK_MIME);
            install.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            if (!(context instanceof Activity))
            {
                install.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            }
            context.startActivity(install);
            return "OK";
        }
        catch (Exception error)
        {
            return "NO_INSTALLER";
        }
    }
}
