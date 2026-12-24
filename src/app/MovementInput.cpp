#include "app/MovementInput.h"
#include "app/PhotoMode.h"

void MovementInput::fly(PhotoMode &photo, const Scene &scene, const Station &station, float aspect, float dt) const {
    const CameraView basis = photo.view(aspect);
    Vec3 wish = normalize(basis.forward) * walker.advance + normalize(basis.right) * walker.strafe + Vec3{0.f, vertical, 0.f};

    if (length(wish) > 1.f)
        wish = normalize(wish);

    if (length(wish) > 1e-4f) {
        constexpr float fast_speed = 6.8f;
        constexpr float slow_speed = 2.f;
        const float fly_speed = walker.walk ? slow_speed : fast_speed;
        photo.move(scene, station, wish * (fly_speed * dt));
    }
}
