package top.fastp2p.cclient;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Process;
import android.provider.Settings;
import android.widget.Toast;

public final class InstallActivity extends Activity {
    private static final String ROOT_UPDATE_PROMPT_SHOWN = "rootUpdatePromptShown";
    private static final int REQUEST_UNKNOWN_SOURCES = 2;
    private static String authorizedMigrateToken;
    private String token;
    private String installPath;
    private boolean started;
    static synchronized void authorizeMigrate(String token) {
        authorizedMigrateToken = token;
    }
    private static synchronized boolean consumeAuthorizedMigrate(String token) {
        if (authorizedMigrateToken == null) return false;
        boolean match = token != null && authorizedMigrateToken.equals(token);
        authorizedMigrateToken = null;
        return match;
    }
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        token = getIntent().getStringExtra("token");
        installPath = getIntent().getStringExtra("install");
        if (state != null && installPath == null) installPath = state.getString("installPath");
        Uri uri = getIntent().getData();
        if (token == null && uri != null && "fastp2p".equals(uri.getScheme()) && "install".equals(uri.getHost()))
            token = uri.getQueryParameter("token");
        if (token != null && !token.matches("[1-9][0-9]{15}")) {
            Toast.makeText(this, "安装 Token 无效", Toast.LENGTH_LONG).show(); finish();
        }
    }
    @Override protected void onSaveInstanceState(Bundle outState) {
        super.onSaveInstanceState(outState);
        if (installPath != null) outState.putString("installPath", installPath);
    }
    @Override protected void onResume() {
        super.onResume();
        if (started || isFinishing()) return;
        started = true;
        if (installPath != null && !installPath.isEmpty()) {
            if (!getPackageManager().canRequestPackageInstalls()) {
                startActivityForResult(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                        Uri.parse("package:" + getPackageName())), REQUEST_UNKNOWN_SOURCES);
                return;
            }
            UpdateInstaller.install(this, installPath);
            finish();
            return;
        }
        if (token == null && !SecretStore.enrolled(this)) {
            Toast.makeText(this, "请使用网关控制台提供的安装链接接入", Toast.LENGTH_LONG).show();
            finishEntry();
            return;
        }
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, 1);
        else startAgent();
    }
    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == REQUEST_UNKNOWN_SOURCES) {
            if (installPath != null && !installPath.isEmpty() && getPackageManager().canRequestPackageInstalls())
                UpdateInstaller.install(this, installPath);
            finish();
        }
    }
    @Override public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(request, permissions, results);
        if (request == 1) startAgent();
    }
    private void startAgent() {
        boolean alreadyEnrolled = SecretStore.enrolled(this);
        String existingToken = "";
        if (alreadyEnrolled) {
            try { existingToken = SecretStore.token(this); } catch (Exception ignored) { }
        }
        if (alreadyEnrolled && token != null && token.equals(existingToken)) token = null;
        boolean wantMigrate = getIntent().getBooleanExtra("migrate", false);
        boolean trusted = false;
        if (wantMigrate) {
            if (consumeAuthorizedMigrate(token)) {
                trusted = true;
            } else if (Build.VERSION.SDK_INT >= 34) {
                int launcherUid = getLaunchedFromUid();
                trusted = launcherUid == Process.myUid() || launcherUid == 0 || launcherUid == 2000;
            } else {
                String caller = getCallingPackage();
                trusted = "com.android.shell".equals(caller) || getPackageName().equals(caller);
            }
        }
        // A token from a link or another app always needs the user's confirmation, also on a
        // device that is not enrolled yet: otherwise any web page could enroll the device into
        // someone else's network with a fastp2p://install link.
        if (token != null && !(wantMigrate && trusted)) {
            final String newToken = token;
            final boolean replace = alreadyEnrolled;
            String tail = token.substring(token.length() - 4);
            AlertDialog dialog = new AlertDialog.Builder(this)
                    .setTitle(replace ? "替换接入凭据" : "接入网络")
                    .setMessage(replace
                            ? "检测到设备已绑定其他安装 Token，是否替换为新的安装 Token（尾号 " + tail + "）？"
                            : "是否使用安装 Token（尾号 " + tail + "）把本设备接入该网络？"
                              + "接入后，同一网络中的其他设备可以通过本设备转发连接。"
                              + "如果这个链接不是你自己从网关控制台打开的，请取消。")
                    .setNegativeButton("取消", (d, button) -> finish())
                    .setPositiveButton(replace ? "替换" : "接入", (d, button) -> launchService(newToken, replace))
                    .create();
            dialog.setOnCancelListener(d -> finish());
            dialog.show();
            return;
        }
        launchService(token, wantMigrate && trusted);
    }
    private void launchService(String serviceToken, boolean migrate) {
        Intent intent = new Intent(this, FastP2PService.class);
        if (serviceToken != null) intent.putExtra("token", serviceToken);
        intent.putExtra("migrate", migrate);
        SecretStore.preferences(this).edit().putBoolean("enabled", true).apply();
        startForegroundService(intent);
        finishEntry();
    }
    private void finishEntry() {
        Intent launch = getIntent();
        if (Intent.ACTION_MAIN.equals(launch.getAction()) && launch.hasCategory(Intent.CATEGORY_LAUNCHER)) {
            SharedPreferences prefs = SecretStore.preferences(this);
            if (!prefs.getBoolean(ROOT_UPDATE_PROMPT_SHOWN, false)) {
                prefs.edit().putBoolean(ROOT_UPDATE_PROMPT_SHOWN, true).apply();
                if (!RootUpdateInstaller.enabled(this)) {
                    startActivity(new Intent(this, RootUpdateActivity.class));
                }
            }
        }
        finish();
    }
}
