#include "Entity.hpp"
#include <cstring>

Entity::Entity() {
    id = -1;
    name[0] = '\0';
    type = ENTITY_TYPE_CIVILIAN;
    controller = CONTROLLER_NONE;

    transform.position = (Vector2){ 0.0f, 0.0f };
    transform.size = (Vector2){ 28.0f, 18.0f };
    color = WHITE;

    currentLayer = Tilemap::LAYER_GROUND;
    isNoclip = false;

    hasHealth = false;
    hasAttributes = false;
    hasEquipment = false;
    hasInventory = false;
    memset(&inventory, 0, sizeof(inventory));
    hasSocialStats = false;
    hasJob = false;
    hasPlayerNeeds = false;
    hasAppearance = false;
    memset(&appearance, 0, sizeof(appearance));

    isActive = false;
}

bool Entity::IsAlive() const {
    if (!hasHealth) return true;
    return health.currentHealth > 0;
}

void Entity::TakeDamage(int damageAmount) {
    if (!hasHealth) return;

    int effectiveDamage = damageAmount;
    if (hasEquipment) {
        effectiveDamage -= equipment.currentOutfit.defense;
        if (effectiveDamage < 1) effectiveDamage = 1;
    }

    health.currentHealth -= effectiveDamage;
    if (health.currentHealth < 0) {
        health.currentHealth = 0;
    }
}

namespace EntityFactory {

    Entity CreatePlayer(int id, const char* playerName, Vector2 startPosition, Color playerColor, ControllerType controllerType) {
        Entity entity;
        entity.id = id;
        std::strncpy(entity.name, playerName, sizeof(entity.name) - 1);
        entity.name[sizeof(entity.name) - 1] = '\0';
        entity.type = ENTITY_TYPE_PRISONER;
        entity.controller = controllerType;

        entity.transform.position = startPosition;
        entity.transform.size = (Vector2){ 28.0f, 18.0f };
        entity.color = playerColor;

        entity.currentLayer = Tilemap::LAYER_GROUND;
        entity.isNoclip = false;

        entity.hasHealth = true;
        entity.health.maxHealth = 100;
        entity.health.currentHealth = 100;

        entity.hasAttributes = true;
        entity.attributes.strength = 20;
        entity.attributes.speed = 20;
        entity.attributes.intellect = 20;

        entity.hasEquipment = true;
        entity.equipment.currentOutfit = Outfit::CreateInmateOutfit();
        entity.equipment.currentWeapon = Weapon::CreateFists();

        entity.hasInventory = true;
        entity.inventory.selectedSlot = -1;
        entity.inventory.equippedOutfit = (ItemSlot){ 3, 100 }; // Prison Outfit

        entity.hasJob = true;
        entity.job.jobType = JOB_JANITOR;
        entity.job.quotaProgress = 0;
        entity.job.quotaRequired = 5;

        entity.hasPlayerNeeds = true;
        entity.playerNeeds.money = 10;
        entity.playerNeeds.fatigue = 14;
        entity.playerNeeds.heat = 0;

        entity.hasSocialStats = false;

        entity.hasAppearance = true;
        std::strncpy(entity.appearance.bodyId, "prisoner_0", sizeof(entity.appearance.bodyId) - 1);
        std::strncpy(entity.appearance.outfitId, "outfit_inmate", sizeof(entity.appearance.outfitId) - 1);
        entity.appearance.direction = CHAR_DIR_DOWN;
        entity.appearance.animTimer = 0.0f;
        entity.appearance.animFrame = 0;
        entity.appearance.isMoving = false;

        entity.isActive = true;
        return entity;
    }

    Entity CreateNpcPrisoner(int id, const char* prisonerName, Vector2 startPosition) {
        Entity entity;
        entity.id = id;
        std::strncpy(entity.name, prisonerName, sizeof(entity.name) - 1);
        entity.name[sizeof(entity.name) - 1] = '\0';
        entity.type = ENTITY_TYPE_PRISONER;
        entity.controller = CONTROLLER_AI;

        entity.transform.position = startPosition;
        entity.transform.size = (Vector2){ 28.0f, 18.0f };
        entity.color = ORANGE;

        entity.currentLayer = Tilemap::LAYER_GROUND;
        entity.isNoclip = false;

        entity.hasHealth = true;
        entity.health.maxHealth = 100;
        entity.health.currentHealth = 100;

        entity.hasAttributes = true;
        entity.attributes.strength = 25;
        entity.attributes.speed = 20;
        entity.attributes.intellect = 15;

        entity.hasEquipment = true;
        entity.equipment.currentOutfit = Outfit::CreateInmateOutfit();
        entity.equipment.currentWeapon = Weapon::CreateFists();

        entity.hasJob = true;
        entity.job.jobType = JOB_LAUNDRY;
        entity.job.quotaProgress = 0;
        entity.job.quotaRequired = 5;

        entity.hasSocialStats = true;
        entity.social.opinion = 50;

        entity.hasPlayerNeeds = false;

        entity.hasAppearance = true;
        std::strncpy(entity.appearance.bodyId, "prisoner_0", sizeof(entity.appearance.bodyId) - 1);
        std::strncpy(entity.appearance.outfitId, "outfit_inmate", sizeof(entity.appearance.outfitId) - 1);
        entity.appearance.direction = CHAR_DIR_DOWN;
        entity.appearance.animTimer = 0.0f;
        entity.appearance.animFrame = 0;
        entity.appearance.isMoving = false;

        entity.isActive = true;
        return entity;
    }

    Entity CreateOfficer(int id, Vector2 startPosition) {
        Entity entity;
        entity.id = id;
        std::strncpy(entity.name, "Officer", sizeof(entity.name) - 1);
        entity.name[sizeof(entity.name) - 1] = '\0';
        entity.type = ENTITY_TYPE_OFFICER;
        entity.controller = CONTROLLER_AI;

        entity.transform.position = startPosition;
        entity.transform.size = (Vector2){ 28.0f, 18.0f };
        entity.color = DARKBLUE;

        entity.currentLayer = Tilemap::LAYER_GROUND;
        entity.isNoclip = false;

        entity.hasHealth = true;
        entity.health.maxHealth = 150;
        entity.health.currentHealth = 150;

        entity.hasAttributes = true;
        entity.attributes.strength = 40;
        entity.attributes.speed = 30;
        entity.attributes.intellect = 30;

        entity.hasEquipment = true;
        entity.equipment.currentOutfit = Outfit::CreateGuardOutfit();
        entity.equipment.currentWeapon = Weapon::CreateBaton();

        entity.hasSocialStats = true;
        entity.social.opinion = 60;

        entity.hasJob = false;
        entity.hasPlayerNeeds = false;

        entity.isActive = true;
        return entity;
    }

    Entity CreateCivilian(int id, const char* civilianName, Vector2 startPosition) {
        Entity entity;
        entity.id = id;
        std::strncpy(entity.name, civilianName, sizeof(entity.name) - 1);
        entity.name[sizeof(entity.name) - 1] = '\0';
        entity.type = ENTITY_TYPE_CIVILIAN;
        entity.controller = CONTROLLER_NONE;

        entity.transform.position = startPosition;
        entity.transform.size = (Vector2){ 22.0f, 18.0f };
        entity.color = PURPLE;

        entity.currentLayer = Tilemap::LAYER_GROUND;
        entity.isNoclip = false;

        entity.hasHealth = false;
        entity.hasAttributes = false;
        entity.hasEquipment = false;
        entity.hasSocialStats = false;
        entity.hasJob = false;
        entity.hasPlayerNeeds = false;

        entity.isActive = true;
        return entity;
    }
}