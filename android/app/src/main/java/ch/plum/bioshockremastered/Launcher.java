package ch.plum.bioshockremastered;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.hardware.Sensor;
import android.hardware.SensorManager;
import android.net.Uri;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

/**
 * Start screen for BioShock Remastered (PC DX11): game data status & import, settings,
 * Plum Productions clickable banner (>= 188 dp height), DD-Turnip-Emu 1-tap downloader,
 * Custom Vulkan driver import, Gyro Aiming settings, and GitHub log export.
 * Localized in English (default) and German (values-de), usable with touch, mouse, and gamepad.
 */
final class Launcher {
    private static final String PLUM_GITHUB_URL = "https://github.com/zwaetschge";

    interface Actions {
        void play();
        void importFolder();
        void importZip();
        void cancelImport();
        void onLanguageChanged(String lang);
        String previewResolution();
        void clearJitCache();
        String jitCacheInfo();
        void downloadDdTurnip();
        void removeDdTurnip();
        String ddTurnipVersion();
        void importCustomDriver();
        void removeCustomDriver();
        String customDriverName();
        void copyLog();
        void exportLog();
        void quit();
    }

    static final int ACCENT = Color.rgb(218, 174, 88), ACCENT2 = Color.rgb(74, 178, 218);
    static final int TEXT = Color.rgb(238, 242, 248), DIM = Color.rgb(156, 168, 186);

    final View root;
    private final Activity a;
    private final Actions act;
    private final SharedPreferences prefs;
    private final LinearLayout panel;
    private final TextView subView, verView, statusTitle, statusText;
    private final String versionName;
    private final ProgressBar bar;
    private final boolean hasGyro;
    private boolean ready, importing;
    private String page = "main";

    private static boolean deviceHasGyro(Context c) {
        SensorManager sm = (SensorManager) c.getSystemService(Context.SENSOR_SERVICE);
        return sm != null && sm.getDefaultSensor(Sensor.TYPE_GYROSCOPE) != null;
    }

    Launcher(Activity a, SharedPreferences prefs, Actions act) {
        this.a = a; this.prefs = prefs; this.act = act;
        this.hasGyro = deviceHasGyro(a);
        FrameLayout fl = new FrameLayout(a);
        fl.addView(new Backdrop(a), new FrameLayout.LayoutParams(-1, -1));

        LinearLayout row = new LinearLayout(a);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(dp(44), dp(24), dp(44), dp(24));

        // left: title + readable Plum Productions clickable banner (>= 188 dp height)
        LinearLayout left = new LinearLayout(a);
        left.setOrientation(LinearLayout.VERTICAL);
        left.setGravity(Gravity.CENTER_VERTICAL);
        TextView t1 = text("BIOSHOCK", 42, TEXT, true);
        t1.setTypeface(Typeface.create(Typeface.SERIF, Typeface.BOLD));
        t1.setLetterSpacing(0.06f);
        TextView t2 = text("REMASTERED", 38, ACCENT, true);
        t2.setTypeface(Typeface.create(Typeface.SERIF, Typeface.BOLD_ITALIC));
        t2.setPadding(0, dp(-8), 0, 0);
        subView = text(S.t(MainActivity.nativeIsLazyJit() ? R.string.app_subtitle_lazy : R.string.app_subtitle), 14, DIM, false);
        subView.setPadding(dp(2), dp(6), 0, 0);
        String ver = "";
        try { ver = a.getPackageManager().getPackageInfo(a.getPackageName(), 0).versionName; } catch (Exception ignored) { }
        versionName = MainActivity.nativeIsLazyJit() ? ver + " · Lazy JIT" : ver + " · AOT + Lazy JIT";
        verView = text(S.f(R.string.version, versionName), 12, Color.argb(180, 156, 168, 186), false);
        verView.setPadding(dp(2), dp(2), 0, 0);
        left.addView(t1); left.addView(t2); left.addView(subView); left.addView(verView);

        // Official trimmed transparent Plum Productions logo rendered at 192 dp height so
        // the embedded https://github.com/zwaetschge URL is crisp and clearly readable.
        ImageView plumLogo = new ImageView(a);
        plumLogo.setImageResource(R.drawable.plum_productions_logo);
        plumLogo.setAdjustViewBounds(true);
        plumLogo.setScaleType(ImageView.ScaleType.FIT_CENTER);
        plumLogo.setContentDescription(S.t(R.string.plum_logo_desc));
        plumLogo.setClickable(true);
        plumLogo.setFocusable(true);
        plumLogo.setOnClickListener(v -> {
            try { a.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(PLUM_GITHUB_URL))); }
            catch (Exception ignored) { }
        });
        LinearLayout.LayoutParams logoLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, dp(192));
        logoLp.topMargin = dp(14);
        left.addView(plumLogo, logoLp);

        left.setPadding(0, 0, dp(24), 0);
        t1.setMaxLines(1); t2.setMaxLines(1);
        t1.addOnLayoutChangeListener((view, l, t, r, b, ol, ot, or, ob) -> {
            int avail = (r - l) - t1.getPaddingLeft() - t1.getPaddingRight();
            if (avail <= 0 || r - l == or - ol) return;
            Paint pt = new Paint(t1.getPaint());
            float full = 44 * a.getResources().getDisplayMetrics().scaledDensity;
            pt.setTextSize(full);
            float w = pt.measureText("REMASTERED") * 1.08f;
            float size = w > avail ? full * avail / w : full;
            int gap = -Math.round(dp(8) * size / full);
            t1.post(() -> {
                t1.setTextSize(TypedValue.COMPLEX_UNIT_PX, size);
                t2.setTextSize(TypedValue.COMPLEX_UNIT_PX, size);
                t2.setPadding(0, gap, 0, 0);
            });
        });
        row.addView(left, new LinearLayout.LayoutParams(0, -1, 1f));

        // right: status card + menu
        LinearLayout right = new LinearLayout(a);
        right.setOrientation(LinearLayout.VERTICAL);
        right.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout card = new LinearLayout(a);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(20), dp(14), dp(20), dp(14));
        card.setBackground(round(Color.argb(170, 14, 20, 30), dp(14), Color.argb(70, 218, 174, 88)));
        statusTitle = text("", 15, TEXT, true);
        statusText = text("", 13, DIM, false);
        statusText.setPadding(0, dp(4), 0, 0);
        bar = new ProgressBar(a, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        bar.setVisibility(View.GONE);
        bar.setProgressTintList(android.content.res.ColorStateList.valueOf(ACCENT));
        card.addView(statusTitle); card.addView(statusText);
        card.addView(bar, new LinearLayout.LayoutParams(-1, dp(10)));
        right.addView(card, new LinearLayout.LayoutParams(-1, -2));
        panel = new LinearLayout(a);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(0, dp(12), 0, dp(4));
        android.widget.ScrollView sv = new android.widget.ScrollView(a);
        sv.setVerticalScrollBarEnabled(false);
        sv.setFillViewport(false);
        sv.addView(panel, new FrameLayout.LayoutParams(-1, -2));
        right.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1f));
        row.addView(right, new LinearLayout.LayoutParams(dp(460), -1));

        fl.addView(row, new FrameLayout.LayoutParams(-1, -1));
        root = fl;
    }

    void refreshTexts() {
        subView.setText(S.t(MainActivity.nativeIsLazyJit() ? R.string.app_subtitle_lazy : R.string.app_subtitle));
        verView.setText(S.f(R.string.version, versionName));
        if (!importing) {
            statusTitle.setText(S.t(ready ? R.string.status_ready : R.string.status_none));
        }
        refreshPage();
    }

    void setReady(boolean ready, String detail) {
        this.ready = ready;
        if (importing) return;
        statusTitle.setText(S.t(ready ? R.string.status_ready : R.string.status_none));
        statusTitle.setTextColor(ready ? Color.rgb(120, 230, 140) : ACCENT);
        statusText.setText(detail);
        bar.setVisibility(View.GONE);
        if (page.equals("main")) showMain();
    }

    void importStarted() {
        importing = true;
        statusTitle.setText(S.t(R.string.status_importing));
        statusTitle.setTextColor(ACCENT);
        statusText.setText(S.t(R.string.status_counting));
        bar.setVisibility(View.VISIBLE); bar.setProgress(0);
        page = "import-run";
        panel.removeAllViews();
        View c = button(S.t(R.string.btn_cancel), false, x -> act.cancelImport());
        panel.addView(c);
        c.requestFocus();
    }

    void importProgress(String file, long done, long total, long bps) {
        if (total > 0) bar.setProgress((int) (1000.0 * done / total));
        String eta = "";
        if (bps > 0 && total > done) {
            long s = (total - done) / bps;
            eta = S.f(R.string.import_eta, s / 60, s % 60);
        }
        statusText.setText(S.f(R.string.import_progress,
                done / 1e9, total / 1e9, bps / 1e6, eta, file));
    }

    void importFinished(boolean ok, String msg) {
        importing = false;
        bar.setVisibility(View.GONE);
        statusTitle.setText(S.t(ok ? R.string.status_ready : R.string.status_import_failed));
        statusTitle.setTextColor(ok ? Color.rgb(120, 230, 140) : Color.rgb(255, 110, 90));
        statusText.setText(msg);
        ready = ok || ready;
        showMain();
    }

    boolean back() {
        if (importing) return true;
        if (!page.equals("main")) { showMain(); return true; }
        return false;
    }

    void showMain() {
        page = "main";
        panel.removeAllViews();
        View play = button(S.t(R.string.btn_play), true, x -> { if (ready) act.play(); });
        play.setEnabled(ready);
        play.setAlpha(ready ? 1f : 0.35f);
        panel.addView(play);
        panel.addView(button(S.t(ready ? R.string.btn_reimport : R.string.btn_import), !ready, x -> showImport()));
        panel.addView(button(S.t(R.string.btn_settings), false, x -> showSettings()));
        panel.addView(button(S.t(R.string.btn_quit), false, x -> act.quit()));
        panel.getChildAt(ready ? 0 : 1).requestFocus();
    }

    void showImport() {
        page = "import";
        panel.removeAllViews();
        TextView info = text(S.t(R.string.import_info), 13, DIM, false);
        info.setPadding(dp(4), 0, dp(4), dp(10));
        panel.addView(info);
        View f = button(S.t(R.string.btn_pick_folder), true, x -> act.importFolder());
        panel.addView(f);
        panel.addView(button(S.t(R.string.btn_pick_zip), false, x -> act.importZip()));
        panel.addView(button(S.t(R.string.btn_back), false, x -> showMain()));
        f.requestFocus();
    }

    static final String[] SETTING_KEYS = {
            "lang", "res", "aspect", "preset", "driver", "fps", "touch",
            "gyro", "gyro_sens", "gyro_inv", "log"
    };
    static final int[] SETTING_LABELS = {
            R.string.set_lang, R.string.set_res, R.string.set_aspect, R.string.set_preset, R.string.set_driver,
            R.string.set_fps, R.string.set_touch,
            R.string.set_gyro, R.string.set_gyro_sens, R.string.set_gyro_inv, R.string.set_log
    };
    static final String[] SETTING_VALS = {
            "English|German",
            "720p|1080p|900p|native|540p",
            "auto|4_3|16_10|16_9|stretch",
            "medium|low|high",
            "auto|turnip|system|custom",
            "60|30",
            "auto|on|off",
            "off|aim|always",
            "0.5|0.75|1.0|1.5|2.0",
            "0|1",
            "0|1",
    };
    static final int[] SETTING_VAL_LABELS = {
            R.string.set_lang_vals, R.string.set_res_vals, R.string.set_aspect_vals, R.string.set_preset_vals, R.string.set_driver_vals,
            R.string.set_fps_vals, R.string.set_touch_vals,
            R.string.set_gyro_vals, R.string.set_gyro_sens_vals, R.string.set_gyro_inv_vals, R.string.set_log_vals
    };

    static String get(SharedPreferences p, String key) {
        if (key.equals("lang") && !p.contains("lang")) return S.defaultLang();
        if (key.equals("gyro_sens") && !p.contains("gyro_sens")) return "1.0";
        for (int i = 0; i < SETTING_KEYS.length; i++)
            if (SETTING_KEYS[i].equals(key)) return p.getString(key, SETTING_VALS[i].split("\\|")[0]);
        return "";
    }

    void refreshPage() {
        switch (page) {
            case "settings": showSettings(); break;
            case "import": showImport(); break;
            default: showMain();
        }
    }

    private Runnable resRefresh;

    void refreshResolutionPreview() {
        if (resRefresh != null && "settings".equals(page)) resRefresh.run();
    }

    void showSettings() {
        page = "settings";
        resRefresh = null;
        panel.removeAllViews();
        View first = null;
        for (int idx = 0; idx < SETTING_KEYS.length; idx++) {
            final String key = SETTING_KEYS[idx];
            if (!hasGyro && key.startsWith("gyro")) continue;
            final int labelRes = SETTING_LABELS[idx];
            final String[] vals = SETTING_VALS[idx].split("\\|");
            final String[] labels = S.list(SETTING_VAL_LABELS[idx]);
            TextView b = (TextView) button("", false, null);
            Runnable refresh = () -> {
                String cur = get(prefs, key);
                int i = 0; for (int k = 0; k < vals.length; k++) if (vals[k].equals(cur)) i = k;
                String valLabel = labels[Math.min(i, labels.length - 1)];
                if (key.equals("res")) {
                    String preview = act.previewResolution();
                    if (preview != null && !preview.isEmpty()) valLabel = valLabel + " · " + preview;
                } else if (key.equals("driver")) {
                    if ("turnip".equals(vals[i])) {
                        String dd = act.ddTurnipVersion();
                        valLabel = (dd != null && !dd.isEmpty())
                                ? S.f(R.string.drv_mode_turnip, dd)
                                : S.t(R.string.drv_mode_turnip_none);
                    } else if ("custom".equals(vals[i])) {
                        String cname = act.customDriverName();
                        valLabel = (cname != null && !cname.isEmpty())
                                ? S.f(R.string.drv_custom_label, cname)
                                : S.t(R.string.drv_custom_none);
                    }
                }
                b.setText(S.f(R.string.setting_line, S.t(labelRes), valLabel));
            };
            if (key.equals("res")) resRefresh = refresh;
            refresh.run();
            b.setOnClickListener(x -> {
                String cur = get(prefs, key);
                int i = 0; for (int k = 0; k < vals.length; k++) if (vals[k].equals(cur)) i = k;
                String next = vals[(i + 1) % vals.length];
                prefs.edit().putString(key, next).apply();
                if (key.equals("lang")) act.onLanguageChanged(next);
                else {
                    refresh.run();
                    if (key.equals("aspect") && resRefresh != null) resRefresh.run();
                }
            });
            panel.addView(b);
            if (first == null) first = b;
            if (key.equals("driver")) {
                String dd = act.ddTurnipVersion();
                String ddBtn = (dd != null && !dd.isEmpty())
                        ? S.f(R.string.btn_update_turnip, dd)
                        : S.t(R.string.btn_download_turnip);
                panel.addView(button(ddBtn, false, x -> act.downloadDdTurnip()));
                if (dd != null && !dd.isEmpty()) {
                    panel.addView(button(S.t(R.string.btn_remove_turnip), false, x -> {
                        act.removeDdTurnip();
                        showSettings();
                    }));
                }
                panel.addView(button(S.t(R.string.btn_import_driver), false, x -> act.importCustomDriver()));
                String cname = act.customDriverName();
                if (cname != null && !cname.isEmpty()) {
                    panel.addView(button(S.f(R.string.btn_remove_driver, cname), false, x -> {
                        act.removeCustomDriver();
                        showSettings();
                    }));
                }
            }
        }
        if (MainActivity.nativeIsLazyJit()) {
            String info = act.jitCacheInfo();
            String label = info != null && !info.isEmpty()
                    ? S.f(R.string.btn_clear_jit_size, info)
                    : S.t(R.string.btn_clear_jit);
            panel.addView(button(label, false, x -> { act.clearJitCache(); showSettings(); }));
        }
        panel.addView(button(S.t(R.string.btn_copy_log), false, x -> act.copyLog()));
        panel.addView(button(S.t(R.string.btn_export_log), false, x -> act.exportLog()));
        TextView note = text(S.t(R.string.settings_note), 12, DIM, false);
        note.setPadding(dp(4), dp(6), dp(4), dp(6));
        panel.addView(note);
        panel.addView(button(S.t(R.string.btn_back), false, x -> showMain()));
        if (first != null) first.requestFocus();
    }

    void setStatusNotice(String msg) { statusText.setText(msg); }

    private View button(String label, boolean primary, View.OnClickListener l) {
        TextView b = text(label, primary ? 18 : 14, TEXT, true);
        b.setTypeface(Typeface.create(Typeface.DEFAULT_BOLD, primary ? Typeface.BOLD_ITALIC : Typeface.BOLD));
        b.setLetterSpacing(0.04f);
        b.setPadding(dp(18), dp(primary ? 14 : 11), dp(18), dp(primary ? 14 : 11));
        b.setFocusable(true); b.setClickable(true);
        StateListDrawable sl = new StateListDrawable();
        GradientDrawable on = round(ACCENT, dp(10), 0);
        sl.addState(new int[] { android.R.attr.state_focused }, on);
        sl.addState(new int[] { android.R.attr.state_pressed }, on);
        sl.addState(new int[] {}, round(primary ? Color.argb(72, 218, 174, 88) : Color.argb(38, 255, 255, 255), dp(10), 0));
        b.setBackground(sl);
        b.setOnFocusChangeListener((v, f) -> {
            ((TextView) v).setTextColor(f ? Color.rgb(14, 18, 24) : TEXT);
            v.animate().scaleX(f ? 1.02f : 1f).scaleY(f ? 1.02f : 1f).setDuration(120).start();
        });
        if (l != null) b.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.topMargin = dp(7);
        b.setLayoutParams(lp);
        return b;
    }

    private TextView text(String s, float sp, int color, boolean bold) {
        TextView t = new TextView(a);
        t.setText(s);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    private GradientDrawable round(int fill, int radius, int stroke) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(radius);
        if (stroke != 0) g.setStroke(dp(1), stroke);
        return g;
    }

    private int dp(float v) { return Math.round(v * a.getResources().getDisplayMetrics().density); }

    private static final class Backdrop extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();
        Backdrop(Activity a) { super(a); }
        @Override protected void onDraw(Canvas c) {
            int w = getWidth(), h = getHeight();
            p.setShader(new LinearGradient(0, 0, w, h, Color.rgb(10, 32, 42), Color.rgb(4, 12, 18), Shader.TileMode.CLAMP));
            c.drawRect(0, 0, w, h, p);
            p.setShader(new LinearGradient(0, h, w * 0.6f, 0, Color.argb(85, 218, 174, 88), Color.argb(0, 218, 174, 88), Shader.TileMode.CLAMP));
            path.reset();
            path.moveTo(w * 0.05f, h); path.lineTo(w * 0.16f, h); path.lineTo(w * 0.60f, 0); path.lineTo(w * 0.49f, 0); path.close();
            c.drawPath(path, p);
            p.setShader(new LinearGradient(0, h, w * 0.7f, 0, Color.argb(75, 42, 168, 176), Color.argb(0, 42, 168, 176), Shader.TileMode.CLAMP));
            path.reset();
            path.moveTo(w * 0.18f, h); path.lineTo(w * 0.21f, h); path.lineTo(w * 0.65f, 0); path.lineTo(w * 0.62f, 0); path.close();
            c.drawPath(path, p);
            p.setShader(null);
        }
    }
}
