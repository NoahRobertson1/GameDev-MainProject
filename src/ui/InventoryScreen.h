#pragma once

#include "data/ItemData.h"
#include "ui/BodyFigure.h"
#include "world/Components.h"

#include <raylib.h>

#include <array>
#include <functional>
#include <vector>

namespace game
{
    // What the inventory screen shows: what the player carries, the state
    // of the weapon in their hands, and their body.
    struct InventoryView
    {
        const Inventory* inventory = nullptr;
        const ItemDefinitions* items = nullptr;
        int magazine = 0;       // The weapon in their hands: rounds in its magazine...
        bool chambered = false; // ...and one in the chamber
        Attachments fitted = 0; // What is fitted to it (bits: see AttachmentBit)...
        std::array<ItemID, AttachmentKindCount> attachmentItems{}; // ...and the item each attachment is (by AttachmentKind)
        std::function<const Texture2D*(ItemID)> icon; // An item's picture (nullptr: none)
        const std::vector<ItemStack>* loot = nullptr; // What is being searched (a container, a body): its slots

        bool hasBody = false;   // Body-part health to show
        HudBody body{};
        float health = 0.0f;    // In all, and the most there can be
        float maxHealth = 0.0f;
        HudNeeds needs;         // Hunger and thirst

        int usingSlot = -1;      // The slot of what is being used (-1: nothing is)...
        float useProgress = 0.0f; // ...and how far along (0..1)
    };

    // The mouse and keys this frame, as the screen needs them (so it can be
    // driven without a window, in the tests).
    struct InventoryInput
    {
        Vector2 mouse{ 0.0f, 0.0f };
        bool clicked = false;  // The button went down this frame...
        bool held = false;     // ...is down...
        bool released = false; // ...came up
        double time = 0.0;     // Seconds (any clock), for telling a double click
        bool toggle = false;   // The inventory key
        bool back = false;     // Esc: puts a document away, or closes
        float wheel = 0.0f;    // The mouse wheel, in notches (up is positive): scrolls the slots
    };

    // What the player asked for, for the game to carry out.
    struct InventoryRequest
    {
        enum class Kind
        {
            None,
            Close,
            Move,       // Slot `from` onto slot `to` (see MoveStack)
            Drop,       // Slot `from` onto the ground
            DropWeapon, // The weapon in their hands onto the ground
            Transfer,   // Slot `from` across: into what is searched, or out of it (see TransferStack)
            Use,        // What is in slot `from`, on body part `to` (-1: wherever it is needed)
            ToWeapon,   // What is in slot `from`: a weapon, into the hands (the one held changes places with it); an attachment, onto the weapon held
            Stow,       // The weapon in the hands into slot `to` (-1: the first empty one)
            Detach      // What is fitted to the weapon in the hands (`to`: an AttachmentKind) back into the inventory
        };
        // Slots are numbered as InventoryScreen's: the inventory's from 0,
        // what is searched from InventoryScreen::LootSlot.
        Kind kind = Kind::None;
        int from = -1;
        int to = -1;
    };

    // Where everything is on the screen: three columns, the weapons and
    // what is chosen on the left, the body in the middle, the slots on the
    // right: five across, as many rows as fit, the rest reached with the
    // mouse wheel.
    struct InventoryLayout
    {
        float scale = 1.0f;
        Rectangle weapon{};  // The weapon in the hands...
        Rectangle second{};  // ...what is fitted to it...
        std::array<Rectangle, AttachmentKindCount> fitted{}; // ...each in its own box there (by AttachmentKind)...
        Rectangle details{}; // ...about what is chosen...
        Rectangle read{};    // ...and its buttons (Read for documents, Use for what can be used)
        Rectangle use{};
        Rectangle drop{};
        Vector2 body{};      // Where the body figure is drawn...
        float bodyScale = 1.0f; // ...this much bigger than BodyFigureWidth x BodyFigureHeight
        std::vector<Rectangle> slots; // One for each slot; those scrolled out of sight have no size
        Rectangle grid{};    // The part of the slots that is seen...
        int rows = 0;        // ...how many rows there are in all...
        int visibleRows = 0; // ...how many of them are seen at once...
        int scroll = 0;      // ...and the first of those (0: the top)
        std::vector<Rectangle> loot; // What is being searched, in a fourth column (none: nothing is)
        Rectangle help{};    // The button that shows what to do (bottom left)
        std::vector<Rectangle> columns; // All of each column: let go of a drag outside these to drop it
    };

    // The inventory, over the world (which goes on, seen darkened through
    // it): the weapon in the hands, the body's health, and the slots, each
    // with a picture of what is in it; what is chosen, described; dragging
    // a stack onto another slot moves it (or tops up the same item), and
    // dragging it out into the clear drops it; documents can be read.
    class InventoryScreen
    {
    public:
        static constexpr int NoSlot = -1;
        static constexpr int WeaponSlot = -2;
        static constexpr int LootSlot = 1000; // The first of what is searched; LootSlot + 1 the next...
        static constexpr int FittedSlot = -10; // What is fitted to the weapon: FittedSlot - AttachmentKind

        static bool IsFitted(int slot) { return slot <= FittedSlot && slot > FittedSlot - static_cast<int>(AttachmentKindCount); }

        static bool IsLoot(int slot) { return slot >= LootSlot; }

        void Open();
        void Close();
        bool IsOpen() const { return open; }

        // What the player asks for this frame (the game closes the screen
        // when asked to: see Close()).
        InventoryRequest Update(const InventoryInput& input, const InventoryView& view, Vector2 screen);

        // Call between BeginDrawing() and EndDrawing().
        void Draw(const InventoryView& view) const;

        // `scroll`: the first row of slots shown (kept within what there is).
        static InventoryLayout Arrange(int slotCount, int lootCount, Vector2 screen, int scroll = 0);
        int Scroll() const { return scroll; }

        // Chooses a slot (NoSlot, WeaponSlot or a slot), and reads it if it is a document.
        void Choose(int slot, bool read = false)
        {
            selected = slot;
            reading = read;
        }
        int Selected() const { return selected; }
        bool Reading() const { return reading; }
        bool ShowingHelp() const { return showHelp; }

    private:
        int SlotAt(const InventoryLayout& layout, Vector2 point) const; // NoSlot, WeaponSlot or a slot
        static bool OnScreenParts(const InventoryLayout& layout, Vector2 point); // Not out in the clear
        const ItemDefinition* SelectedItem(const InventoryView& view) const;
        static const ItemStack* StackAt(const InventoryView& view, int slot); // nullptr: no such slot
        static bool CanUse(const InventoryView& view, int slot); // Something to use, in the inventory

        bool open = false;
        int selected = NoSlot;
        int hovered = NoSlot;
        int pressed = NoSlot;  // Where the button went down on something
        Vector2 pressedAt{ 0.0f, 0.0f };
        bool dragging = false;
        bool reading = false;  // The chosen document's text is shown
        bool showHelp = false; // What to do is shown
        int scroll = 0;        // The first row of slots shown
        Vector2 mouse{ 0.0f, 0.0f };
        int lastClicked = NoSlot; // For a double click: where...
        double lastClickTime = -1.0; // ...and when
    };
}
