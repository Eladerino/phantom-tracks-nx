package com.ntrrecomp.engine;

import java.util.List;

/** Where the corner minimap goes by default (DsPad.defaultMapRect), without Android's classes: a unit test covers it.
 *  Rectangles are {left, top, right, bottom} in pixels. */
final class MapPlace {
    static final float MIN_SHRINK = 2f / 3f;

    private MapPlace() {}

    /**
     * The bottom-left corner if no button is there. Otherwise the lowest free place in the bar beside the picture, just
     * above a control (over the D-pad, say), so the map stays off the game's own buttons: smaller if the bar is too
     * narrow for it, down to MIN_SHRINK. With hardly any bar (21:9) it is over the picture: above the D-pad first, as
     * the game's hearts and Menu button are in the corners. With no room anywhere (L switched on), right of the button
     * in the corner.
     *
     * @param mapHeight the map's height (it is 4:3)
     * @param margin    the room kept around it
     * @param barWidth  the bar's width: the picture starts there
     * @param buttons   the controls on the left but the D-pad
     * @param dpad      the D-pad's (or stick's) box, or null: the corner may reach over its lower edge, no other place
     */
    static float[] place(float screenHeight, float mapHeight, float margin, float barWidth, List<float[]> buttons,
                         float[] dpad) {
        final float w = mapHeight * 4f / 3f;
        final float fits = Math.min(1f, (barWidth - margin) / w);
        if (fits < MIN_SHRINK && dpad != null) {
            final float[] r = at(dpad[1] - margin, w, mapHeight, margin);
            if (r[1] >= margin && free(r, buttons)) return r;
        }

        final float[] corner = at(screenHeight - margin, w, mapHeight, margin);
        if (free(corner, buttons)) return corner;

        if (fits >= MIN_SHRINK) {
            float[] best = null;
            for (int i = 0; i <= buttons.size(); i++) {
                final float[] under = i < buttons.size() ? buttons.get(i) : dpad;
                if (under == null) continue;
                final float[] r = at(under[1] - margin, w * fits, mapHeight * fits, margin);
                if (r[1] < margin || !free(r, buttons) || (dpad != null && overlap(r, dpad))) continue;
                if (best == null || r[3] > best[3]) best = r;
            }
            if (best != null) return best;
        }

        for (float[] b : buttons) {
            if (!overlap(corner, b)) continue;
            corner[0] = Math.max(corner[0], b[2] + margin);
            corner[2] = corner[0] + w;
        }
        return corner;
    }

    private static float[] at(float bottom, float w, float h, float left) {
        return new float[] {left, bottom - h, left + w, bottom};
    }

    private static boolean free(float[] r, List<float[]> boxes) {
        for (float[] b : boxes) if (overlap(r, b)) return false;
        return true;
    }

    private static boolean overlap(float[] a, float[] b) {
        return a[0] < b[2] && a[2] > b[0] && a[1] < b[3] && a[3] > b[1];
    }
}
