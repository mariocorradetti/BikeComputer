package it.bikecomputer.app;

import android.content.Context;
import android.graphics.*;
import android.view.View;

/** Decorative speed scale; the actual reading is a separate accessible TextView. */
final class SpeedDial extends View {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF arc = new RectF();
    private float speed;
    SpeedDial(Context c) { super(c); setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO); }
    void setSpeed(float value) {
        speed = Float.isFinite(value) ? Math.max(0f, Math.min(60f, value)) : 0f;
        invalidate();
    }
    @Override protected void onDraw(Canvas c) {
        super.onDraw(c);
        float w=getWidth(), h=getHeight(), cx=w/2, cy=h/2;
        float r=Math.min(w,h)*0.43f;
        arc.set(cx-r,cy-r,cx+r,cy+r);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setStrokeWidth(r*0.075f);
        paint.setColor(0xff30415a);
        c.drawArc(arc,135,270,false,paint);
        paint.setColor(0xfffb923c);
        c.drawArc(arc,135,270*speed/60f,false,paint);
        paint.setStrokeWidth(r*0.012f);
        for(int i=0;i<=12;i++) {
            double a=Math.toRadians(135+i*22.5);
            float x=(float)Math.cos(a), y=(float)Math.sin(a);
            paint.setColor(i<=speed/5f?0xfffb923c:0xff70829b);
            c.drawLine(cx+x*r*0.86f,cy+y*r*0.86f,cx+x*r*0.92f,cy+y*r*0.92f,paint);
        }
    }
}
