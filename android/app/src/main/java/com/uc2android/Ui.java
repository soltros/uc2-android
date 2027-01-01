package com.uc2android;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

/** Shared styling for the launcher and settings screens (framework Views only). */
public final class Ui {

    private Ui() {}

    public static int dp(Context c, float v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, c.getResources().getDisplayMetrics()));
    }

    public static LinearLayout card(Context c) {
        LinearLayout l = new LinearLayout(c);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setBackgroundResource(R.drawable.card_bg);
        int p = dp(c, 20);
        l.setPadding(p, p, p, p);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = dp(c, 14);
        l.setLayoutParams(lp);
        return l;
    }

    public static Button primaryButton(Context c, String label) {
        Button b = new Button(c);
        b.setText(label);
        b.setAllCaps(false);
        b.setBackgroundResource(R.drawable.btn_primary);
        b.setTextColor(new ColorStateList(new int[][]{
                {-android.R.attr.state_enabled}, {}}, new int[]{
                c.getColor(R.color.uc2_text_dim), 0xFFFFFFFF}));
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        b.setGravity(Gravity.CENTER);
        b.setMinHeight(0);
        b.setMinimumHeight(0);
        int h = dp(c, 16);
        b.setPadding(h, 0, h, 0);
        b.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(c, 56)));
        return b;
    }

    public static Button secondaryButton(Context c, String label) {
        Button b = rowBase(c, label, R.drawable.btn_secondary);
        b.setGravity(Gravity.CENTER);
        b.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(c, 52)));
        return b;
    }

    public static Button rowButton(Context c, String label) {
        Button b = rowBase(c, label, R.drawable.btn_row);
        b.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
        b.setPadding(dp(c, 16), 0, dp(c, 16), 0);
        b.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(c, 52)));
        return b;
    }

    private static Button rowBase(Context c, String label, int background) {
        Button b = new Button(c);
        b.setText(label);
        b.setAllCaps(false);
        b.setBackgroundResource(background);
        b.setTextColor(new ColorStateList(new int[][]{
                {-android.R.attr.state_enabled}, {}}, new int[]{
                c.getColor(R.color.uc2_text_dim), c.getColor(R.color.uc2_text)}));
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        b.setMinHeight(0);
        b.setMinimumHeight(0);
        return b;
    }

    public static TextView sectionLabel(Context c, String label) {
        TextView t = new TextView(c);
        t.setText(label);
        t.setTextColor(c.getColor(R.color.uc2_text_dim));
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(0, dp(c, 18), 0, dp(c, 8));
        return t;
    }

    public static TextView body(Context c, String label) {
        TextView t = new TextView(c);
        t.setText(label);
        t.setTextColor(c.getColor(R.color.uc2_text));
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        return t;
    }
}
