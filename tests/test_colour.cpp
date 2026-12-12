// cm/colour.hpp: ks's palette, hue along t, a part per lobe or pass.

#include "cm/colour.hpp"

#include "check.hpp"

namespace {

void CheckHsl() {
  // CSS Color 4's reference points.
  const cm::Rgb red = cm::Hsl(0, 1, 0.5), green = cm::Hsl(120, 1, 0.5), blue = cm::Hsl(240, 1, 0.5);
  CHECK_NEAR(red.r, 1, 1e-12);
  CHECK_NEAR(red.g, 0, 1e-12);
  CHECK_NEAR(red.b, 0, 1e-12);
  CHECK_NEAR(green.g, 1, 1e-12);
  CHECK_NEAR(green.r, 0, 1e-12);
  CHECK_NEAR(blue.b, 1, 1e-12);
  CHECK_NEAR(blue.g, 0, 1e-12);
  const cm::Rgb grey = cm::Hsl(123, 0, 0.4);
  CHECK_NEAR(grey.r, 0.4, 1e-12);
  CHECK_NEAR(grey.g, 0.4, 1e-12);
  CHECK_NEAR(grey.b, 0.4, 1e-12);
  // The hue wraps either way.
  const cm::Rgb a = cm::Hsl(200, 0.75, 0.62), b = cm::Hsl(200 + 720, 0.75, 0.62),
                c = cm::Hsl(200 - 360, 0.75, 0.62);
  CHECK_NEAR(a.r, b.r, 1e-12);
  CHECK_NEAR(a.b, c.b, 1e-12);
  // ks's hue(0), hsl(200, 75%, 62%): rgb(85, 182, 231), to the byte.
  CHECK_NEAR(a.r * 255, 85.0, 1.5);
  CHECK_NEAR(a.g * 255, 182.0, 1.5);
  CHECK_NEAR(a.b * 255, 231.0, 1.5);
}

void CheckParts() {
  CHECK(cm::Parts(*cm::Parse("1:1 0.5:-7 0.25:17")) == 8);  // differences 8 and 24: 8-fold
  CHECK(cm::Parts(*cm::Parse("1:3")) == 1);                 // a circle is one part
  CHECK(cm::Parts(cm::SphereCurve{3, 7, 1}) == 6);
  CHECK(cm::Parts(cm::SphereCurve{-2, 5, 1}) == 4);
}

void CheckHues() {
  using cm::Colouring;
  CHECK_NEAR(cm::HueAt(Colouring::kAlongT, 0, 1), 200, 1e-12);
  CHECK_NEAR(cm::HueAt(Colouring::kAlongT, 0.5, 1), 380, 1e-12);
  CHECK_NEAR(cm::HueAt(Colouring::kAlongT, 1.25, 1), 290, 1e-12);  // t is taken mod 1
  // Seamless at the closing point: just before t = 1 is a full turn round from t = 0.
  const cm::Rgb start = cm::ColourAt(Colouring::kAlongT, 0, 1),
                end = cm::ColourAt(Colouring::kAlongT, 1 - 1e-9, 1);
  CHECK_NEAR(start.r, end.r, 1e-6);
  CHECK_NEAR(start.g, end.g, 1e-6);
  CHECK_NEAR(start.b, end.b, 1e-6);

  // Per part: ks's 200 + 47 k, constant over each part, stepping at k / n.
  CHECK_NEAR(cm::HueAt(Colouring::kPerPart, 0, 6), 200, 1e-12);
  CHECK_NEAR(cm::HueAt(Colouring::kPerPart, 1.0 / 6 - 1e-9, 6), 200, 1e-12);
  CHECK_NEAR(cm::HueAt(Colouring::kPerPart, 1.0 / 6 + 1e-9, 6), 247, 1e-12);
  CHECK_NEAR(cm::HueAt(Colouring::kPerPart, 1 - 1e-12, 6), 200 + 47 * 5, 1e-12);
  CHECK_NEAR(cm::HueAt(Colouring::kPerPart, 0.7, 0), 200, 1e-12);  // no parts is one part

  // The sphere's parts are its passes: p = 1 reaches the south pole at t = 1/2 and changes there.
  const int passes = cm::Parts(cm::SphereCurve{1, 12, 1});
  CHECK(cm::HueAt(Colouring::kPerPart, 0.49, passes) != cm::HueAt(Colouring::kPerPart, 0.51, passes));
}

}  // namespace

int main() {
  CheckHsl();
  CheckParts();
  CheckHues();
  return cm::test::Finish();
}
