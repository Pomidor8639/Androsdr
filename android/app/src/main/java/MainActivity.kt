package org.sdrpp.sdrpp;

import android.app.NativeActivity;
import android.app.AlertDialog;
import android.app.PendingIntent;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.BroadcastReceiver;
import android.content.ClipboardManager;
import android.content.ClipData;
import android.content.Context;
import android.content.DialogInterface;
import android.content.pm.PackageManager;
import android.hardware.usb.*;
import android.Manifest;
import android.os.Build;
import android.os.Bundle;
import android.os.Looper;
import android.view.View;
import android.view.WindowManager;
import android.view.KeyEvent;
import android.view.inputmethod.InputMethodManager;
import android.util.Log;
import android.content.res.AssetManager;

import androidx.core.app.ActivityCompat;

import androidx.core.content.PermissionChecker;

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.io.*;

private const val ACTION_USB_PERMISSION = "org.sdrpp.sdrpp.USB_PERMISSION";

private val usbReceiver = object : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (ACTION_USB_PERMISSION == intent.action) {
            synchronized(this) {
                val _this = context as? MainActivity ?: return;
                val device: UsbDevice? = intent.getParcelableExtra(UsbManager.EXTRA_DEVICE);
                if (device != null && intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false)) {
                    val conn = _this.usbManager?.openDevice(device);
                    if (conn != null) {
                        _this.SDR_device = device;
                        _this.SDR_conn = conn;
                        _this.SDR_VID = device.getVendorId();
                        _this.SDR_PID = device.getProductId();
                        _this.SDR_FD = conn.getFileDescriptor();
                    }
                    else {
                        Log.e("AndroSDR", "Failed to open USB device: " + device.deviceName);
                    }
                }

                // Hide again the system bars
                _this.hideSystemBars();
            }
        }
    }
}

class MainActivity : NativeActivity() {
    private val TAG : String = "AndroSDR";
    private var usbReceiverRegistered : Boolean = false;
    public var usbManager : UsbManager? = null;
    public var SDR_device : UsbDevice? = null;
    public var SDR_conn : UsbDeviceConnection? = null;
    public var SDR_VID : Int = -1;
    public var SDR_PID : Int = -1;
    public var SDR_FD : Int = -1;

    fun checkAndAsk(permissions: Array<String>) {
        val missing = permissions.filter {
            PermissionChecker.checkSelfPermission(this, it) != PackageManager.PERMISSION_GRANTED
        };
        if (missing.isNotEmpty()) {
            ActivityCompat.requestPermissions(this, missing.toTypedArray(), 1);
        }
    }

    public fun hideSystemBars() {
        // Keep screen on like games / SDR monitors
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN or WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        // Extend edge-to-edge into display cutout area (API 28+)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            val lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }

        val decorView = getWindow().getDecorView();
        val uiOptions = (
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            or View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
            or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
            or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
            or View.SYSTEM_UI_FLAG_FULLSCREEN
        );
        decorView.setSystemUiVisibility(uiOptions);
    }

    public override fun onCreate(savedInstanceState: Bundle?) {
        // Enable true immersive fullscreen before activity window renders
        hideSystemBars();
        getWindow().getDecorView().setOnSystemUiVisibilityChangeListener { visibility ->
            if ((visibility and View.SYSTEM_UI_FLAG_FULLSCREEN) == 0 ||
                (visibility and View.SYSTEM_UI_FLAG_HIDE_NAVIGATION) == 0) {
                hideSystemBars();
            }
        };

        // Ask for required dangerous storage permissions in a single prompt
        checkAndAsk(arrayOf(
            Manifest.permission.WRITE_EXTERNAL_STORAGE,
            Manifest.permission.READ_EXTERNAL_STORAGE
        ));

        // TODO: Have the main code wait until these two permissions are available

        // Register USB permission receiver
        usbManager = getSystemService(Context.USB_SERVICE) as UsbManager;
        val filter = IntentFilter(ACTION_USB_PERMISSION);
        registerReceiver(usbReceiver, filter);
        usbReceiverRegistered = true;

        // Get permission for all connected USB devices
        val devList = usbManager?.getDeviceList();
        if (devList != null) {
            var reqCode = 0;
            for ((_, dev) in devList) {
                val permissionIntent = PendingIntent.getBroadcast(
                    this,
                    reqCode++,
                    Intent(ACTION_USB_PERMISSION),
                    PendingIntent.FLAG_UPDATE_CURRENT
                );
                usbManager?.requestPermission(dev, permissionIntent);
            }
        }

        super.onCreate(savedInstanceState)
    }

    public override fun onDestroy() {
        if (usbReceiverRegistered) {
            try {
                unregisterReceiver(usbReceiver);
            }
            catch (e: IllegalArgumentException) {
                Log.w(TAG, "USB receiver was already unregistered");
            }
            usbReceiverRegistered = false;
        }
        try {
            SDR_conn?.close();
        }
        catch (e: Exception) {
            Log.w(TAG, "Error closing USB connection: " + e.message);
        }
        SDR_conn = null;
        super.onDestroy();
    }

    public override fun onResume() {
        // Hide bars again
        hideSystemBars();
        super.onResume();
    }

    public override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemBars();
        }
    }

    fun showSoftInput() {
        runOnUiThread {
            val inputMethodManager = getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager;
            val target = currentFocus ?: window.decorView;
            inputMethodManager.showSoftInput(target, InputMethodManager.SHOW_IMPLICIT);
        }
    }

    fun hideSoftInput() {
        runOnUiThread {
            val inputMethodManager = getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager;
            val token = window.decorView.windowToken;
            if (token != null) {
                inputMethodManager.hideSoftInputFromWindow(token, 0);
            }
            hideSystemBars();
        }
    }

    fun getDisplayDensity(): Float {
        val density = resources.displayMetrics.density;
        return if (density < 1.0f) 1.0f else density;
    }

    fun getSafeInsetLeft(): Int {
        return try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                window.decorView.rootWindowInsets?.displayCutout?.safeInsetLeft ?: 0
            } else 0
        } catch (e: Exception) {
            0
        }
    }

    fun getSafeInsetTop(): Int {
        return try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                window.decorView.rootWindowInsets?.displayCutout?.safeInsetTop ?: 0
            } else 0
        } catch (e: Exception) {
            0
        }
    }

    fun getSafeInsetRight(): Int {
        return try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                window.decorView.rootWindowInsets?.displayCutout?.safeInsetRight ?: 0
            } else 0
        } catch (e: Exception) {
            0
        }
    }

    fun getSafeInsetBottom(): Int {
        return try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                window.decorView.rootWindowInsets?.displayCutout?.safeInsetBottom ?: 0
            } else 0
        } catch (e: Exception) {
            0
        }
    }

    private fun readClipboardOnUiThread(): String {
        return try {
            val clipboard = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager;
            val clip = clipboard.primaryClip ?: return "";
            if (clip.itemCount <= 0) return "";
            clip.getItemAt(0).coerceToText(this)?.toString() ?: ""
        } catch (e: Exception) {
            Log.w(TAG, "Clipboard read failed: " + e.message);
            ""
        }
    }

    fun getClipboardText(): String {
        if (Looper.myLooper() == Looper.getMainLooper()) {
            return readClipboardOnUiThread();
        }
        var result = "";
        val latch = CountDownLatch(1);
        runOnUiThread {
            result = readClipboardOnUiThread();
            latch.countDown();
        }
        try {
            latch.await(250, TimeUnit.MILLISECONDS);
        } catch (e: InterruptedException) {
            Thread.currentThread().interrupt();
        }
        return result;
    }

    fun setClipboardText(text: String) {
        runOnUiThread {
            try {
                val clipboard = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager;
                val clip = ClipData.newPlainText("AndroSDR", text);
                clipboard.setPrimaryClip(clip);
            } catch (e: Exception) {
                Log.w(TAG, "Clipboard write failed: " + e.message);
            }
        }
    }

    // Queue for the Unicode characters to be polled from native code (via pollUnicodeChar())
    private var unicodeCharacterQueue: LinkedBlockingQueue<Int> = LinkedBlockingQueue()

    // We assume dispatchKeyEvent() of the NativeActivity is actually called for every
    // KeyEvent and not consumed by any View before it reaches here
    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (event.action == KeyEvent.ACTION_DOWN) {
            val ch = event.getUnicodeChar(event.metaState)
            if (ch != 0) {
                unicodeCharacterQueue.offer(ch)
            }
        }
        return super.dispatchKeyEvent(event)
    }

    fun pollUnicodeChar(): Int {
        return unicodeCharacterQueue.poll() ?: 0
    }

    public fun createIfDoesntExist(path: String) {
        // This is a directory, create it in the filesystem
        var folder = File(path);
        var success = true;
        if (!folder.exists()) {
            success = folder.mkdirs();
        }
        if (!success) {
            Log.e(TAG, "Could not create folder with path " + path);
        }
    }

    public fun extractDir(aman: AssetManager, local: String, rsrc: String): Int {
        val flist = aman.list(rsrc) ?: return 0;
        var ecount = 0;
        for (fp in flist) {
            val lpath = local + "/" + fp;
            val rpath = rsrc + "/" + fp;

            Log.w(TAG, "Extracting '" + rpath + "' to '" + lpath + "'");

            // Create local path if non-existent
            createIfDoesntExist(local);

            // Create if directory
            val ext = extractDir(aman, lpath, rpath);

            // Extract if file
            if (ext == 0) {
                aman.open(rpath).use { input ->
                    FileOutputStream(lpath).use { output ->
                        input.copyTo(output);
                    }
                }
            }

            ecount++;
        }
        return ecount;
    }

    public fun getAppDir(): String {
        val fdir = getFilesDir().getAbsolutePath();

        // Extract all resources to the app directory
        val aman = getAssets();
        extractDir(aman, fdir + "/res", "res");
        createIfDoesntExist(fdir + "/modules");

        return fdir;
    }
}
