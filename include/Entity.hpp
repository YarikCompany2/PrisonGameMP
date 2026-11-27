#pragma once
#include "Tilemap.hpp"
#include "raylib.h"
#include "Weapon.hpp"
#include "Outfit.hpp"
#include "ItemDatabase.hpp"

enum EntityType {
    ENTITY_TYPE_PRISONER,
    ENTITY_TYPE_OFFICER,
    ENTITY_TYPE_CIVILIAN
};

enum ControllerType {
    CONTROLLER_LOCAL_PLAYER,
    CONTROLLER_NETWORK_PLAYER,
    CONTROLLER_AI,
    CONTROLLER_NONE
};

enum PrisonJobType {
    JOB_UNEMPLOYED,
    JOB_JANITOR,
    JOB_LAUNDRY,
    JOB_KITCHEN,
    JOB_WOODSHOP,
    JOB_METALSHOP
};

enum CharacterDirection {
    CHAR_DIR_DOWN  = 0,
    CHAR_DIR_RIGHT = 1,
    CHAR_DIR_UP    = 2,
    CHAR_DIR_LEFT  = 3
};

struct CharacterAppearance {
    char bodyId[32];
    char outfitId[32];
    int direction;
    float animTimer;
    int animFrame;
    bool isMoving;
};

struct Transform2D {
    Vector2 position;
    Vector2 size;
};

struct HealthStats {
    int maxHealth;
    int currentHealth;
};

struct CharacterAttributes {
    int strength;
    int speed;
    int intellect;
};

struct SocialStats {
    int opinion;
};

struct Equipment {
    Outfit currentOutfit;
    Weapon currentWeapon;
};

struct JobComponent {
    PrisonJobType jobType;
    int quotaProgress;
    int quotaRequired;
};

struct PlayerNeeds {
    int money;
    int fatigue;
    int heat;
};

class Entity {
public:
    int id;
    char name[32];
    EntityType type;
    ControllerType controller;

    Transform2D transform;
    Color color;

    int currentLayer;
    bool isNoclip;

    bool hasHealth;
    HealthStats health;

    bool hasAttributes;
    CharacterAttributes attributes;

    bool hasEquipment;
    Equipment equipment;

    bool hasInventory;
    InventoryComponent inventory;

    bool hasSocialStats;
    SocialStats social;

    bool hasJob;
    JobComponent job;

    bool hasPlayerNeeds;
    PlayerNeeds playerNeeds;

    bool hasAppearance;
    CharacterAppearance appearance;

    bool isActive;

    Entity();

    bool IsAlive() const;
    void TakeDamage(int damageAmount);
};

namespace EntityFactory {
    Entity CreatePlayer(int id, const char* playerName, Vector2 startPosition, Color playerColor, ControllerType controllerType);
    Entity CreateNpcPrisoner(int id, const char* prisonerName, Vector2 startPosition);
    Entity CreateOfficer(int id, Vector2 startPosition);
    Entity CreateCivilian(int id, const char* civilianName, Vector2 startPosition);
}