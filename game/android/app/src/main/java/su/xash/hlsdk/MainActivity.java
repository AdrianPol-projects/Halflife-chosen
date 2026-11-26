package su.xash.hlsdk;

import android.app.Activity;
import android.content.ComponentName;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Bundle;

public class MainActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        // Half-Life Chosen's engine first, then an official Xash3D FWGS (test or release build)
        String pkg = null;
        for (String candidate : new String[] { "com.adrianpol.halflifechosen", "su.xash.engine.test", "su.xash.engine" }) {
            try {
                getPackageManager().getPackageInfo(candidate, 0);
                pkg = candidate;
                break;
            } catch (PackageManager.NameNotFoundException e) {
                // not installed
            }
        }
        if (pkg == null) {
            startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse("https://github.com/FWGS/xash3d-fwgs/releases/tag/continuous")).setFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
            finish();
            return;
        }

        startActivity(new Intent().setComponent(new ComponentName(pkg, "su.xash.engine.XashActivity"))
                .setFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK)
                .putExtra("gamedir", "valve")
                .putExtra("gamelibdir", getApplicationInfo().nativeLibraryDir)
                .putExtra("package", getPackageName()));
        finish();
    }
}
