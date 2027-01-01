package com.uc2android;

import android.app.Activity;
import android.content.SharedPreferences;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

/** Full-screen graphics settings page; changes save immediately, apply on next launch. */
public class GraphicsActivity extends Activity {
    private Graphics graphics;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(getColor(R.color.ic_launcher_background));
        int pad = Ui.dp(this, 16);
        root.setPadding(pad, pad, pad, pad);

        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        TextView title = new TextView(this);
        title.setText("Graphics & controls");
        title.setTextColor(getColor(R.color.uc2_text));
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        header.addView(title, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        Button done = Ui.primaryButton(this, "Done");
        LinearLayout.LayoutParams doneLp = (LinearLayout.LayoutParams) done.getLayoutParams();
        doneLp.width = ViewGroup.LayoutParams.WRAP_CONTENT;
        doneLp.height = Ui.dp(this, 52);
        done.setMinimumWidth(Ui.dp(this, 110));
        done.setOnClickListener(v -> finish());
        header.addView(done);
        root.addView(header);

        graphics = new Graphics(this);
        root.addView(graphics.build(), new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        Button reset = Ui.secondaryButton(this, "Reset settings");
        ((LinearLayout.LayoutParams) reset.getLayoutParams()).topMargin = Ui.dp(this, 12);
        reset.setOnClickListener(v -> {
            SharedPreferences p = getSharedPreferences("graphics-" + Build.MODEL, MODE_PRIVATE);
            p.edit().clear().apply();
            graphics.refreshPanel();
        });
        root.addView(reset);

        setContentView(root);
    }
}
