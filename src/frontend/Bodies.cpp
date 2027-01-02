#include "frontend/Bodies.hpp"

namespace {
Vec3 mirrored(float side, Vec3 v) { return {side * v.x, v.y, v.z}; }
constexpr Vec3 kEye{0.03f, 0.02f, 0.015f};
}  // namespace

Sculpture gorillaBody(Sex sex, bool fine) {
    const bool male = sex == Sex::Male;
    const Vec3 fur = male ? Vec3{0.12f, 0.115f, 0.12f} : Vec3{0.20f, 0.145f, 0.11f};
    const Vec3 silver{0.56f, 0.56f, 0.57f}, skin = male ? Vec3{0.17f, 0.155f, 0.155f} : Vec3{0.27f, 0.20f, 0.17f};
    const float bulk = male ? 1 : 0.92f;
    Sculpture s(fine);
    s.ellipsoid({0, 1.12f, -0.05f}, {0.45f * bulk, 0.42f, 0.72f}, fur, 0.1f, 0.24f);
    s.ellipsoid({0, 1.26f, 0.40f}, {0.50f * bulk, 0.45f, 0.42f}, fur, 0.2f);
    s.ellipsoid({0, 0.98f, -0.52f}, {0.41f, 0.38f, 0.34f}, fur, 0.2f);
    s.ellipsoid({0, 0.86f, 0.0f}, {0.36f, 0.27f, 0.45f}, fur, 0.2f);  // belly
    s.cone({0, 1.45f, 0.55f}, {0, 1.70f, 0.86f}, 0.32f, 0.23f, fur, 0.2f);
    s.ellipsoid({0, 1.80f, 0.94f}, {0.225f, 0.25f, 0.25f}, fur, 0.1f);
    if (male) s.ellipsoid({0, 1.99f, 0.84f}, {0.10f, 0.15f, 0.23f}, fur, 0.14f, -0.35f);  // crest
    s.ellipsoid({0, 1.845f, 1.13f}, {0.19f, 0.045f, 0.07f}, skin, 0.05f, 0, {}, 0.1f);    // brow
    s.ellipsoid({0, 1.67f, 1.17f}, {0.155f, 0.125f, 0.13f}, skin, 0.08f, 0, {}, 0);       // muzzle
    s.ellipsoid({0, 1.58f, 1.10f}, {0.145f, 0.09f, 0.14f}, skin, 0.06f, 0, {}, 0.2f);     // jaw
    s.ellipsoid({0, 1.735f, 1.285f}, {0.075f, 0.045f, 0.035f}, skin * 0.75f, 0.03f, 0, {}, 0);
    s.paint({0, 1.70f, 1.27f}, {0.19f, 0.21f, 0.16f}, skin, 0.02f, 0);
    if (male) s.paint({0, 1.45f, -0.28f}, {0.62f, 0.42f, 0.52f}, silver, 0.13f);
    s.paint({0, 1.10f, 0.80f}, {0.27f, 0.24f, 0.16f}, skin * 1.1f, 0.08f, 0.35f);  // bare chest
    for (const float side : {-1.0f, 1.0f}) {
        const auto at = [&](float x, float y, float z) { return mirrored(side, {x, y, z}); };
        s.ellipsoid(at(0.235f, 1.80f, 0.93f), {0.035f, 0.065f, 0.045f}, skin, 0.03f, 0, {}, 0);  // ear
        if (fine) s.paint(at(0.083f, 1.780f, 1.215f), {0.05f, 0.042f, 0.05f}, skin, 0.015f, 0.1f);
        s.ball(at(0.082f, 1.780f, 1.208f), {0.032f, 0.026f, 0.024f}, {0.30f, 0.17f, 0.07f}, {}, -1);
        s.ball(at(0.083f, 1.780f, 1.222f), {0.015f, 0.015f, 0.014f}, kEye, {}, -1);
        s.ball(at(0.032f, 1.73f, 1.306f), {0.016f, 0.011f, 0.008f}, kEye);  // nostril

        const Joint arm{side, 1.38f, 0.48f}, leg{-side, 0.95f, -0.48f};
        s.ellipsoid(at(0.47f * bulk, 1.38f, 0.48f), {0.21f, 0.23f, 0.23f}, fur, 0.18f, 0, {side * 0.4f, 1.38f, 0.48f});
        s.cone(at(0.54f, 1.30f, 0.48f), at(0.62f, 0.76f, 0.46f), 0.175f, 0.13f, fur, 0.08f, arm);
        s.cone(at(0.62f, 0.76f, 0.46f), at(0.59f, 0.22f, 0.66f), 0.15f, 0.09f, fur, 0.06f, arm);
        s.ellipsoid(at(0.59f, 0.12f, 0.71f), {0.10f, 0.085f, 0.10f}, skin, 0.05f, 0, arm, 0);
        for (int finger = 0; finger < 4; ++finger) {
            const float x = 0.525f + 0.044f * float(finger);
            s.cone(at(x, 0.12f, 0.77f), at(x, 0.045f, 0.80f), 0.028f, 0.026f, skin, 0.015f, arm, 0);
        }
        s.cone(at(0.27f, 0.95f, -0.46f), at(0.39f, 0.52f, -0.28f), 0.24f, 0.155f, fur, 0.12f, leg);
        s.cone(at(0.39f, 0.52f, -0.28f), at(0.38f, 0.14f, -0.48f), 0.145f, 0.09f, fur, 0.06f, leg);
        s.ellipsoid(at(0.38f, 0.065f, -0.38f), {0.10f, 0.065f, 0.19f}, skin, 0.05f, 0, leg, 0);
    }
    return s;
}

Sculpture humanBody(Sex sex, bool fine) {
    const bool male = sex == Sex::Male;
    const Vec3 skin{0.66f, 0.45f, 0.32f}, hair = male ? Vec3{0.14f, 0.09f, 0.06f} : Vec3{0.36f, 0.19f, 0.09f};
    const Vec3 cloth = male ? Vec3{0.20f, 0.34f, 0.60f} : Vec3{0.72f, 0.20f, 0.29f}, leather{0.30f, 0.19f, 0.11f};
    const Vec3 metal{0.62f, 0.62f, 0.65f}, wood{0.45f, 0.31f, 0.18f};
    constexpr float kCloth = 0.25f;  // slightly rough
    Sculpture s(fine);
    s.ellipsoid({0, 0.96f, -0.01f}, {male ? 0.155f : 0.18f, 0.13f, 0.125f}, cloth, 0.05f, 0, {}, kCloth);
    s.ellipsoid({0, 1.12f, 0}, {male ? 0.145f : 0.12f, 0.16f, 0.10f}, cloth, 0.1f, 0, {}, kCloth);
    s.ellipsoid({0, 1.31f, 0}, {male ? 0.19f : 0.155f, 0.17f, 0.12f}, cloth, 0.1f, 0, {}, kCloth);
    const float shoulder = male ? 0.18f : 0.15f;
    s.cone({-shoulder, 1.43f, -0.01f}, {shoulder, 1.43f, -0.01f}, 0.068f, 0.068f, cloth, 0.08f, {}, kCloth);
    // Tunic of the man, dress of the woman.
    s.cone({0, 0.98f, 0}, {0, male ? 0.70f : 0.56f, 0}, 0.15f, male ? 0.20f : 0.23f, cloth * 0.93f, 0.05f, {}, kCloth);
    s.cutBelow(male ? 0.66f : 0.52f);
    s.cone({0, 1.45f, -0.01f}, {0, 1.60f, 0.005f}, 0.058f, 0.05f, skin, 0.05f, {}, 0);
    s.ellipsoid({0, 1.725f, 0.005f}, {0.088f, 0.12f, 0.108f}, skin, 0.03f, 0, {}, 0);
    s.ellipsoid({0, 1.645f, 0.04f}, {0.064f, 0.055f, 0.062f}, skin, 0.05f, 0, {}, 0);
    s.ellipsoid({0, 1.775f, -0.028f}, {0.104f, 0.10f, 0.108f}, hair, 0.015f);
    if (male) {
        s.ellipsoid({0, 1.61f, 0.072f}, {0.062f, 0.055f, 0.04f}, hair, 0.02f);
    } else {
        s.ellipsoid({0, 1.62f, -0.085f}, {0.092f, 0.17f, 0.045f}, hair, 0.05f);
        s.cone({0, 1.52f, -0.095f}, {0, 1.27f, -0.125f}, 0.06f, 0.03f, hair, 0.05f);
    }
    s.paint({0, 1.03f, 0}, {0.3f, 0.022f, 0.3f}, leather, 0.012f, 0);                                  // belt
    s.paint({0, 1.47f, 0.10f}, {male ? 0.07f : 0.085f, 0.09f, 0.08f}, skin, 0.012f, 0);                // neckline
    s.tube({{0, 1.755f, 0.100f}, {0, 1.725f, 0.114f}, {0, 1.698f, 0.112f}}, 0.009f, 0.015f, skin);     // nose
    s.ball({0, 1.70f, 0.110f}, {0.017f, 0.012f, 0.014f}, skin);
    s.ball({0, 1.655f, 0.102f}, {0.024f, 0.006f, 0.008f}, {0.52f, 0.25f, 0.21f});                      // mouth
    for (const float side : {-1.0f, 1.0f}) {
        const auto at = [&](float x, float y, float z) { return mirrored(side, {x, y, z}); };
        s.ball(at(0.034f, 1.738f, 0.095f), {0.0145f, 0.0095f, 0.008f}, {0.9f, 0.88f, 0.85f}, {}, 0);
        s.ball(at(0.034f, 1.738f, 0.1005f), {0.007f, 0.0085f, 0.005f}, kEye, {}, -1);
        s.tube({at(0.018f, 1.762f, 0.108f), at(0.036f, 1.767f, 0.105f), at(0.053f, 1.760f, 0.094f)}, 0.005f, 0.004f, hair);  // eyebrow
        s.ball(at(0.092f, 1.715f, 0.005f), {0.011f, 0.028f, 0.018f}, skin * 0.95f);

        const Joint arm{-side, 1.43f, 0}, leg{side, 0.90f, 0};
        s.cone(at(shoulder + 0.02f, 1.42f, -0.01f), at(0.265f, 1.27f, -0.01f), 0.062f, 0.058f, cloth, 0.04f, arm, kCloth);  // sleeve
        s.cone(at(0.26f, 1.28f, -0.01f), at(0.30f, 1.15f, -0.01f), 0.044f, 0.040f, skin, 0.015f, arm, 0);
        s.cone(at(0.30f, 1.15f, -0.01f), at(0.345f, 0.90f, 0.08f), 0.041f, 0.028f, skin, 0.02f, arm, 0);
        s.ellipsoid(at(0.352f, 0.835f, 0.10f), {0.026f, 0.052f, 0.038f}, skin, 0.02f, 0, arm, 0);
        s.cone(at(0.352f, 0.85f, 0.125f), at(0.335f, 0.81f, 0.145f), 0.014f, 0.012f, skin, 0.01f, arm, 0);  // thumb
        s.cone(at(0.088f, 0.88f, 0), at(0.098f, 0.49f, 0.015f), 0.060f, 0.056f, skin, 0.03f, leg, 0);
        s.ellipsoid(at(0.10f, 0.36f, -0.018f), {0.054f, 0.12f, 0.056f}, skin, 0.03f, 0, leg, 0);  // calf
        s.cone(at(0.098f, 0.49f, 0.015f), at(0.10f, 0.10f, -0.01f), 0.052f, 0.036f, skin, 0.03f, leg, 0);
        s.cone(at(0.10f, 0.20f, -0.01f), at(0.10f, 0.08f, -0.005f), 0.047f, 0.044f, leather, 0.015f, leg, 0);  // boot
        s.ellipsoid(at(0.10f, 0.045f, 0.055f), {0.045f, 0.042f, 0.115f}, leather, 0.03f, 0, leg, 0);
    }
    const Joint hand{1, 1.43f, 0};  // the spear moves with the right arm
    const Vec3 grip{-0.355f, 0.83f, 0.13f};
    s.tube({grip + Vec3{0, -0.70f, -0.14f}, grip, grip + Vec3{0, 1.25f, 0.25f}}, 0.017f, 0.015f, wood, 0, hand);
    s.tube({grip + Vec3{0, 1.17f, 0.234f}, grip + Vec3{0, 1.27f, 0.254f}}, 0.024f, 0.022f, leather, 3, hand);
    s.ball(grip + Vec3{0, 1.40f, 0.28f}, {0.042f, 0.17f, 0.018f}, metal, hand);
    return s;
}

Sculpture goatBody(Sex sex, bool fine) {
    const bool male = sex == Sex::Male;
    const Vec3 coat = male ? Vec3{0.62f, 0.52f, 0.40f} : Vec3{0.68f, 0.58f, 0.45f};
    const Vec3 pale{0.86f, 0.81f, 0.72f}, dark{0.23f, 0.17f, 0.13f}, horn{0.42f, 0.35f, 0.27f}, hoof{0.13f, 0.11f, 0.10f};
    Sculpture s(fine);
    s.ellipsoid({0, 1.03f, 0}, {0.285f, 0.31f, 0.60f}, coat, 0.1f);
    s.ellipsoid({0, 0.94f, -0.05f}, {0.27f, 0.27f, 0.42f}, coat, 0.1f);  // belly
    s.ellipsoid({0, 1.09f, 0.42f}, {0.245f, 0.34f, 0.28f}, coat, 0.14f);
    s.ellipsoid({0, 1.10f, -0.46f}, {0.24f, 0.27f, 0.28f}, coat, 0.14f);
    s.cone({0, 1.22f, 0.52f}, {0, 1.62f, 0.90f}, 0.20f, 0.115f, coat, 0.14f);
    if (male) s.cone({0, 1.08f, 0.66f}, {0, 1.45f, 0.90f}, 0.13f, 0.08f, coat * 0.75f, 0.1f);  // mane under the neck
    s.ellipsoid({0, 1.72f, 0.99f}, {0.102f, 0.125f, 0.155f}, coat, 0.08f);
    s.cone({0, 1.69f, 1.08f}, {0, 1.565f, 1.30f}, 0.088f, 0.058f, coat, 0.06f);
    s.cone({0, 1.60f, 1.10f}, {0, 1.535f, 1.27f}, 0.055f, 0.04f, coat, 0.04f);  // jaw
    s.cone({0, 1.22f, -0.70f}, {0, 1.36f, -0.86f}, 0.055f, 0.03f, dark, 0.05f);
    s.paint({0, 0.72f, -0.02f}, {0.20f, 0.14f, 0.45f}, pale, 0.07f);          // belly
    s.paint({0, 1.40f, -0.05f}, {0.055f, 0.13f, 0.75f}, dark, 0.03f);         // line along the back
    s.paint({0, 1.55f, 1.33f}, {0.08f, 0.075f, 0.07f}, fine ? coat + (pale - coat) * 0.4f : pale, fine ? 0.05f : 0.02f, fine ? 0.2f : 0.4f);    // muzzle
    s.paint({0, 1.585f, 1.365f}, {0.036f, 0.022f, 0.03f}, dark, 0.012f, 0);   // nose
    s.paint({0, 1.18f, -0.80f}, {0.13f, 0.17f, 0.10f}, pale, 0.03f);          // under the tail
    if (male) s.tube({{0, 1.53f, 1.20f}, {0, 1.38f, 1.19f}, {0, 1.20f, 1.13f}}, 0.055f, 0.01f, dark * 1.4f, 0, {}, 1);
    for (const float side : {-1.0f, 1.0f}) {
        const auto at = [&](float x, float y, float z) { return mirrored(side, {x, y, z}); };
        s.cone(at(0.085f, 1.745f, 0.93f), at(0.185f, 1.735f, 0.89f), 0.026f, 0.034f, coat * 0.9f, 0.03f);  // ear
        s.cone(at(0.185f, 1.735f, 0.89f), at(0.275f, 1.70f, 0.865f), 0.034f, 0.014f, coat * 0.9f, 0.02f);
        if (fine) s.paint(at(0.095f, 1.735f, 1.06f), {0.03f, 0.034f, 0.04f}, coat * 0.7f, 0.015f, 0.2f);  // no long hair on the eye
        s.ball(at(0.092f, 1.735f, 1.06f), {0.016f, 0.021f, 0.024f}, {0.55f, 0.36f, 0.08f}, {}, 0);
        s.ball(at(0.101f, 1.735f, 1.065f), {0.010f, 0.009f, 0.016f}, kEye, {}, -1);
        if (male)
            s.tube({at(0.05f, 1.80f, 0.98f), at(0.085f, 2.06f, 0.95f), at(0.15f, 2.25f, 0.76f), at(0.21f, 2.27f, 0.50f), at(0.25f, 2.12f, 0.29f)},
                   0.056f, 0.015f, horn, 13);
        else
            s.tube({at(0.045f, 1.81f, 0.97f), at(0.06f, 1.94f, 0.93f), at(0.08f, 2.03f, 0.84f)}, 0.03f, 0.008f, horn, 6);

        const Joint front{side, 1.0f, 0.46f}, back{-side, 1.0f, -0.46f};
        const float x = 0.155f;
        s.cone(at(x, 1.0f, 0.44f), at(x, 0.58f, 0.47f), 0.13f, 0.062f, coat, 0.09f, front);
        s.cone(at(x, 0.58f, 0.47f), at(x, 0.11f, 0.46f), 0.056f, 0.039f, dark, 0.05f, front);
        s.cone(at(x, 0.11f, 0.465f), at(x, 0.03f, 0.485f), 0.042f, 0.054f, hoof, 0.015f, front, 0);
        s.cone(at(x, 1.0f, -0.44f), at(x + 0.02f, 0.64f, -0.37f), 0.17f, 0.085f, coat, 0.09f, back);
        s.cone(at(x + 0.02f, 0.64f, -0.37f), at(x + 0.01f, 0.45f, -0.55f), 0.078f, 0.047f, coat * 0.8f, 0.05f, back);
        s.cone(at(x + 0.01f, 0.45f, -0.55f), at(x, 0.11f, -0.50f), 0.047f, 0.038f, dark, 0.04f, back);
        s.cone(at(x, 0.11f, -0.50f), at(x, 0.03f, -0.48f), 0.042f, 0.054f, hoof, 0.015f, back, 0);
    }
    return s;
}

Sculpture rabbitBody(Sex sex, bool fine) {
    const bool male = sex == Sex::Male;
    const Vec3 coat = male ? Vec3{0.47f, 0.39f, 0.31f} : Vec3{0.66f, 0.54f, 0.41f};
    const Vec3 pale{0.90f, 0.86f, 0.79f}, white{0.97f, 0.96f, 0.94f}, pink{0.80f, 0.55f, 0.50f};
    Sculpture s(fine);
    s.ellipsoid({0, 0.62f, -0.34f}, {0.35f, 0.39f, 0.42f}, coat, 0.1f);
    s.ellipsoid({0, 0.59f, 0.10f}, {0.29f, 0.31f, 0.46f}, coat, 0.16f);
    s.ellipsoid({0, 0.62f, 0.42f}, {0.24f, 0.28f, 0.24f}, coat, 0.14f);
    s.cone({0, 0.74f, 0.45f}, {0, 1.0f, 0.68f}, 0.20f, 0.16f, coat, 0.12f);
    s.ellipsoid({0, 1.10f, 0.76f}, {0.18f, 0.19f, 0.24f}, coat, 0.08f);
    s.ellipsoid({0, 1.04f, 0.95f}, {0.115f, 0.10f, 0.11f}, coat, 0.07f);
    s.ellipsoid({0, 0.75f, -0.80f}, {0.13f, 0.14f, 0.13f}, white, 0.03f);     // tail
    s.paint({0, 0.33f, 0.05f}, {0.20f, 0.16f, 0.55f}, pale, 0.07f);           // belly
    s.paint({0, 0.72f, 0.68f}, {0.15f, 0.20f, 0.12f}, pale, 0.06f);           // throat
    s.paint({0, 1.00f, 1.03f}, {0.10f, 0.075f, 0.09f}, pale, 0.025f, 0.6f);   // muzzle
    s.paint({0, 1.075f, 1.065f}, {0.032f, 0.022f, 0.03f}, pink, 0.01f, 0);    // nose
    for (const float side : {-1.0f, 1.0f}) {
        const auto at = [&](float x, float y, float z) { return mirrored(side, {x, y, z}); };
        s.ellipsoid(at(0.085f, 0.99f, 0.93f), {0.075f, 0.07f, 0.08f}, coat, 0.04f);  // cheek
        s.cone(at(0.075f, 1.22f, 0.68f), at(0.115f, 1.50f, 0.60f), 0.045f, 0.075f, coat, 0.03f);  // ear
        s.cone(at(0.115f, 1.50f, 0.60f), at(0.15f, 1.86f, 0.52f), 0.075f, 0.022f, coat, 0.03f);
        s.paint(at(0.125f, 1.55f, 0.665f), {0.042f, 0.25f, 0.05f}, pink, 0.015f, 0.3f);
        s.paint(at(0.152f, 1.88f, 0.52f), {0.06f, 0.07f, 0.06f}, coat * 0.45f, 0.03f);
        s.paint(at(0.165f, 1.14f, 0.83f), {0.05f, 0.062f, 0.068f}, pale, 0.015f, fine ? 0.2f : 1);  // no long hair on the eye
        s.ball(at(0.160f, 1.14f, 0.835f), {0.026f, 0.040f, 0.042f}, kEye, {}, -1);
        for (const float up : {-0.03f, 0.0f, 0.03f})  // whiskers
            s.tube({at(0.07f, 1.02f, 1.02f), at(0.17f, 1.02f + up, 1.03f), at(0.27f, 1.0f + 2 * up, 0.99f)}, 0.004f, 0.002f, white);

        // The front legs move together, and so do the back ones: it leaps.
        const Joint front{1, 0.55f, 0.42f}, back{-1, 0.50f, -0.36f};
        s.cone(at(0.13f, 0.52f, 0.43f), at(0.135f, 0.10f, 0.47f), 0.10f, 0.052f, coat, 0.07f, front);
        s.ellipsoid(at(0.135f, 0.055f, 0.52f), {0.058f, 0.05f, 0.10f}, pale, 0.03f, 0, front);
        s.ellipsoid(at(0.23f, 0.46f, -0.33f), {0.15f, 0.29f, 0.30f}, coat, 0.07f, 0, back);
        s.cone(at(0.24f, 0.22f, -0.46f), at(0.235f, 0.07f, -0.46f), 0.09f, 0.062f, coat, 0.06f, back);
        s.cone(at(0.235f, 0.065f, -0.46f), at(0.235f, 0.055f, -0.02f), 0.062f, 0.055f, pale, 0.05f, back);
    }
    return s;
}
