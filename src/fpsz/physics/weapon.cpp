#include "src/fpsz/physics/weapon.hpp"

#include "src/fpsz/physics/projectile.hpp"

namespace fpsz {

ProjectilePhysicsProperties physicsPropertiesForWeapon(WeaponType weapon_type) {
    switch (weapon_type) {
        case WeaponType::k_test_ball: {
            TestBall const ball;
            return {ball.collisionVolume().radius_mm, ball.massKg(), ball.restitution(),
                    ball.airDragCoeff()};
        }
        case WeaponType::k_chaingun: {
            ChaingunRound const round;
            return {round.collisionVolume().radius_mm, round.massKg(), round.restitution(),
                    round.airDragCoeff()};
        }
        case WeaponType::k_disc_launcher: {
            DiscProjectile const disc;
            return {disc.collisionVolume().radius_mm, disc.massKg(), disc.restitution(),
                    disc.airDragCoeff()};
        }
        case WeaponType::k_grenade_launcher: {
            GrenadeProjectile const grenade;
            return {grenade.collisionVolume().radius_mm, grenade.massKg(), grenade.restitution(),
                    grenade.airDragCoeff()};
        }
    }
    return physicsPropertiesForWeapon(WeaponType::k_test_ball);
}

WeaponFiringProperties firingPropertiesForWeapon(WeaponType weapon_type) {
    switch (weapon_type) {
        case WeaponType::k_test_ball: {
            TestBall const ball;
            return {ball.fireCooldownNs(), ball.launchSpeedMmPerSecond(), ball.lifetimeNs()};
        }
        case WeaponType::k_chaingun: {
            ChaingunRound const round;
            return {round.fireCooldownNs(), round.launchSpeedMmPerSecond(), round.lifetimeNs()};
        }
        case WeaponType::k_disc_launcher: {
            DiscProjectile const disc;
            return {disc.fireCooldownNs(), disc.launchSpeedMmPerSecond(), disc.lifetimeNs()};
        }
        case WeaponType::k_grenade_launcher: {
            GrenadeProjectile const grenade;
            return {grenade.fireCooldownNs(), grenade.launchSpeedMmPerSecond(),
                    grenade.lifetimeNs()};
        }
    }
    return firingPropertiesForWeapon(WeaponType::k_test_ball);
}

WeaponExplosionProperties explosionPropertiesForWeapon(WeaponType weapon_type) {
    switch (weapon_type) {
        case WeaponType::k_test_ball:
        case WeaponType::k_chaingun:
            return {false, 0.0, 0.0};
        case WeaponType::k_disc_launcher: {
            DiscProjectile const disc;
            return {true, disc.explosionRadiusMm(), disc.explosionPeakImpulse()};
        }
        case WeaponType::k_grenade_launcher: {
            GrenadeProjectile const grenade;
            return {true, grenade.explosionRadiusMm(), grenade.explosionPeakImpulse()};
        }
    }
    return {false, 0.0, 0.0};
}

}  // namespace fpsz
