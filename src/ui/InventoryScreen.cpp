#include "ui/InventoryScreen.h"

#include "items/ItemUse.h"
#include "ui/UiFont.h"

#include <raymath.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <format>
#include <sstream>
#include <string>
#include <vector>

namespace game
{
    namespace
    {
        constexpr int Columns = 5;            // Slots across; the rows that do not fit are scrolled to
        constexpr int LootColumns = 2;        // What is searched: a tall grid
        constexpr float Slot = 76.0f;         // At 720 lines: a slot's side...
        constexpr float Gap = 8.0f;           // ...the space between slots...
        constexpr float ColumnGap = 56.0f;    // ...and between the columns
        constexpr float LeftWidth = 300.0f;   // The weapons and details column
        constexpr float WeaponHeight = 120.0f;
        constexpr float SecondHeight = 92.0f;
        constexpr float DetailsHeight = 180.0f; // Enough for a description and the buttons
        constexpr float HelpButton = 26.0f;
        constexpr float BodyScale = 2.8f;     // The body figure's size (BodyFigure units)
        constexpr float ButtonWidth = 128.0f;
        constexpr float ButtonHeight = 32.0f;
        constexpr float DragStart = 6.0f;     // Pixels the mouse moves, held down, before it drags
        constexpr float WeaponAspect = 2.5f;  // As the weapon's picture (see Renderer::MakeItemIcons)
        constexpr double DoubleClick = 0.35;  // Seconds between the clicks of a double click

        // See-through: the world shows darkened behind it all.
        constexpr Color Dim{ 0, 0, 0, 165 };
        constexpr Color BoxColor{ 20, 24, 22, 170 };
        constexpr Color LootBoxColor{ 30, 26, 20, 170 }; // What is searched: a little warmer
        constexpr Color BoxHoverColor{ 60, 70, 62, 200 };
        constexpr Color EdgeColor{ 150, 156, 144, 110 };
        constexpr Color SelectedColor{ 220, 226, 190, 255 };
        constexpr Color TextColor{ 230, 230, 220, 255 };
        constexpr Color FaintColor{ 160, 164, 154, 255 };
        constexpr Color ShadowColor{ 0, 0, 0, 170 };
        constexpr Color ButtonColor{ 44, 52, 46, 220 };
        constexpr Color ButtonHoverColor{ 78, 96, 70, 240 };
        constexpr Color PaperColor{ 214, 206, 184, 255 };
        constexpr Color InkColor{ 46, 40, 34, 255 };

        void DrawShadowed(const char* text, float x, float y, int size, Color colour)
        {
            DrawUiText(text, static_cast<int>(x) + 1, static_cast<int>(y) + 1, size, Fade(ShadowColor, colour.a / 255.0f));
            DrawUiText(text, static_cast<int>(x), static_cast<int>(y), size, colour);
        }

        int FontSize(float size, float scale)
        {
            return std::max(10, static_cast<int>(std::lround(size * scale)));
        }

        // Splits text into lines no wider than `width` (and at its own line breaks).
        std::vector<std::string> Wrap(const std::string& text, int fontSize, float width)
        {
            std::vector<std::string> lines;
            std::istringstream paragraphs(text);
            std::string paragraph;
            while (std::getline(paragraphs, paragraph))
            {
                std::istringstream words(paragraph);
                std::string word;
                std::string line;
                while (words >> word)
                {
                    const std::string longer = line.empty() ? word : line + " " + word;
                    if (!line.empty() && static_cast<float>(MeasureUiText(longer.c_str(), fontSize)) > width)
                    {
                        lines.push_back(line);
                        line = word;
                    }
                    else
                    {
                        line = longer;
                    }
                }
                lines.push_back(line); // An empty paragraph stays as a gap
            }
            return lines;
        }

        // An item's picture, as big as fits in `area` without stretching.
        void DrawIcon(const Texture2D* icon, Rectangle area, Color tint)
        {
            if (icon == nullptr || icon->width <= 0 || icon->height <= 0)
            {
                return;
            }
            const float fit = std::min(area.width / static_cast<float>(icon->width), area.height / static_cast<float>(icon->height));
            const float width = static_cast<float>(icon->width) * fit;
            const float height = static_cast<float>(icon->height) * fit;
            const Rectangle to{ area.x + (area.width - width) * 0.5f, area.y + (area.height - height) * 0.5f, width, height };
            // Render textures are upside down.
            DrawTexturePro(*icon, { 0.0f, 0.0f, static_cast<float>(icon->width), -static_cast<float>(icon->height) }, to,
                           { 0.0f, 0.0f }, 0.0f, tint);
        }

        int LootCount(const InventoryView& view)
        {
            return view.loot != nullptr ? static_cast<int>(view.loot->size()) : 0;
        }

        // The body part under a point (-1: none).
        int PartAt(const InventoryLayout& layout, Vector2 point)
        {
            for (std::size_t part = 0; part < BodyPartCount; ++part)
            {
                if (CheckCollisionPointRec(point, BodyPartBounds(part, layout.body.x, layout.body.y, layout.bodyScale)))
                {
                    return static_cast<int>(part);
                }
            }
            return -1;
        }

        Rectangle Inset(Rectangle box, float by)
        {
            return { box.x + by, box.y + by, box.width - 2.0f * by, box.height - 2.0f * by };
        }

        void DrawButton(Rectangle bounds, const char* label, bool hovered, float scale)
        {
            DrawRectangleRec(bounds, hovered ? ButtonHoverColor : ButtonColor);
            DrawRectangleLinesEx(bounds, 1.0f, EdgeColor);
            const int size = FontSize(17.0f, scale);
            DrawUiText(label, static_cast<int>(bounds.x + (bounds.width - static_cast<float>(MeasureUiText(label, size))) * 0.5f),
                     static_cast<int>(bounds.y + (bounds.height - static_cast<float>(size)) * 0.5f), size, TextColor);
        }
    }

    void InventoryScreen::Open()
    {
        open = true;
        pressed = NoSlot;
        dragging = false;
        reading = false;
    }

    void InventoryScreen::Close()
    {
        open = false;
        pressed = NoSlot;
        dragging = false;
        reading = false;
    }

    InventoryLayout InventoryScreen::Arrange(int slotCount, int lootCount, Vector2 screen, int scroll)
    {
        InventoryLayout layout;
        const float scale = std::clamp(std::min(screen.y / 720.0f, screen.x / 1280.0f), 0.6f, 2.5f);
        layout.scale = scale;
        const float slot = Slot * scale;
        const float gap = Gap * scale;
        const int rows = std::max(1, (slotCount + Columns - 1) / Columns);
        const float gridWidth = static_cast<float>(Columns) * slot + static_cast<float>(Columns - 1) * gap;
        const float leftWidth = LeftWidth * scale;
        const float bodyScale = BodyScale * scale;
        const float bodyWidth = BodyFigureWidth * bodyScale;
        const float columnGap = ColumnGap * scale;
        const float spacing = 20.0f * scale;
        const float leftFixed = (WeaponHeight + SecondHeight) * scale + 2.0f * spacing;
        const int lootRows = (lootCount + LootColumns - 1) / LootColumns;
        const float lootWidth = static_cast<float>(LootColumns) * slot + static_cast<float>(LootColumns - 1) * gap;
        const float lootHeight = static_cast<float>(lootRows) * slot + static_cast<float>(std::max(lootRows - 1, 0)) * gap;
        // As tall as the other columns; the slots show the rows that fit in that.
        const float height = std::max({ lootHeight, leftFixed + DetailsHeight * scale, BodyFigureHeight * bodyScale });
        const int visibleRows = std::clamp(static_cast<int>((height + gap) / (slot + gap)), 1, rows);
        scroll = std::clamp(scroll, 0, rows - visibleRows);
        const float width = leftWidth + bodyWidth + gridWidth + 2.0f * columnGap + (lootCount > 0 ? lootWidth + columnGap : 0.0f);
        const float left = std::round((screen.x - width) * 0.5f);
        const float top = std::round((screen.y - height) * 0.5f);

        // Left: the weapons, and about what is chosen.
        layout.weapon = { left, top, leftWidth, WeaponHeight * scale };
        layout.second = { left, layout.weapon.y + layout.weapon.height + spacing, leftWidth, SecondHeight * scale };
        {
            // What is fitted: a row of square boxes inside it.
            const float inset = 6.0f * scale;
            const float side = layout.second.height - 2.0f * inset;
            for (std::size_t i = 0; i < layout.fitted.size(); ++i)
            {
                layout.fitted[i] = { layout.second.x + inset + static_cast<float>(i) * (side + inset), layout.second.y + inset, side, side };
            }
        }
        const float detailsTop = layout.second.y + layout.second.height + spacing;
        layout.details = { left, detailsTop, leftWidth, DetailsHeight * scale };
        const float buttonY = layout.details.y + layout.details.height - (ButtonHeight + Gap) * scale;
        layout.drop = { left + leftWidth - (ButtonWidth + Gap) * scale, buttonY, ButtonWidth * scale, ButtonHeight * scale };
        layout.read = { layout.drop.x - gap - ButtonWidth * scale, buttonY, ButtonWidth * scale, ButtonHeight * scale };
        layout.use = layout.read; // Documents are read, other things used: never both

        // Middle: the body, its top level with the weapons.
        const float bodyLeft = left + leftWidth + columnGap;
        layout.body = { bodyLeft, top };
        layout.bodyScale = bodyScale;

        // Right: the slots.
        const float gridLeft = bodyLeft + bodyWidth + columnGap;
        layout.rows = rows;
        layout.visibleRows = visibleRows;
        layout.scroll = scroll;
        layout.grid = { gridLeft, top, gridWidth, static_cast<float>(visibleRows) * (slot + gap) - gap };
        for (int i = 0; i < slotCount; ++i)
        {
            const float column = static_cast<float>(i % Columns);
            const int row = i / Columns - scroll;
            layout.slots.push_back(row >= 0 && row < visibleRows
                                       ? Rectangle{ gridLeft + column * (slot + gap), top + static_cast<float>(row) * (slot + gap), slot, slot }
                                       : Rectangle{}); // Scrolled out of sight
        }
        // Further right: what is being searched.
        const float lootLeft = gridLeft + gridWidth + columnGap;
        for (int i = 0; i < lootCount; ++i)
        {
            const float column = static_cast<float>(i % LootColumns);
            const float row = static_cast<float>(i / LootColumns);
            layout.loot.push_back({ lootLeft + column * (slot + gap), top + row * (slot + gap), slot, slot });
        }
        const float margin = 16.0f * scale;
        layout.help = { margin, screen.y - margin - HelpButton * scale, HelpButton * scale, HelpButton * scale };
        layout.columns = { { left, top, leftWidth, height }, { bodyLeft, top, bodyWidth, height }, { gridLeft, top, gridWidth, height } };
        if (lootCount > 0)
        {
            layout.columns.push_back({ lootLeft, top, lootWidth, height });
        }
        return layout;
    }

    int InventoryScreen::SlotAt(const InventoryLayout& layout, Vector2 point) const
    {
        if (CheckCollisionPointRec(point, layout.weapon))
        {
            return WeaponSlot;
        }
        for (std::size_t i = 0; i < layout.fitted.size(); ++i)
        {
            if (CheckCollisionPointRec(point, layout.fitted[i]))
            {
                return FittedSlot - static_cast<int>(i);
            }
        }
        for (std::size_t i = 0; i < layout.slots.size(); ++i)
        {
            if (CheckCollisionPointRec(point, layout.slots[i]))
            {
                return static_cast<int>(i);
            }
        }
        for (std::size_t i = 0; i < layout.loot.size(); ++i)
        {
            if (CheckCollisionPointRec(point, layout.loot[i]))
            {
                return LootSlot + static_cast<int>(i);
            }
        }
        return NoSlot;
    }

    bool InventoryScreen::OnScreenParts(const InventoryLayout& layout, Vector2 point)
    {
        return std::any_of(layout.columns.begin(), layout.columns.end(),
                           [&](const Rectangle& column) { return CheckCollisionPointRec(point, column); });
    }

    const ItemDefinition* InventoryScreen::SelectedItem(const InventoryView& view) const
    {
        if (view.inventory == nullptr || view.items == nullptr)
        {
            return nullptr;
        }
        if (selected == WeaponSlot)
        {
            return view.items->Find(view.inventory->weapon);
        }
        if (IsFitted(selected))
        {
            const std::size_t kind = static_cast<std::size_t>(FittedSlot - selected);
            return (view.fitted & (1u << kind)) != 0 ? view.items->Find(view.attachmentItems[kind]) : nullptr;
        }
        const ItemStack* stack = StackAt(view, selected);
        return stack != nullptr ? view.items->Find(stack->item) : nullptr;
    }

    bool InventoryScreen::CanUse(const InventoryView& view, int slot)
    {
        // Only from the inventory: what is searched is taken first.
        const ItemStack* stack = slot >= 0 && !IsLoot(slot) ? StackAt(view, slot) : nullptr;
        const ItemDefinition* item = stack != nullptr && view.items != nullptr ? view.items->Find(stack->item) : nullptr;
        return item != nullptr && (IsUsable(*item) || item->kind == ItemKind::Weapon || item->kind == ItemKind::Attachment);
    }

    const ItemStack* InventoryScreen::StackAt(const InventoryView& view, int slot)
    {
        if (IsLoot(slot))
        {
            const std::size_t index = static_cast<std::size_t>(slot - LootSlot);
            return view.loot != nullptr && index < view.loot->size() ? &(*view.loot)[index] : nullptr;
        }
        if (view.inventory != nullptr && slot >= 0 && slot < static_cast<int>(view.inventory->slots.size()))
        {
            return &view.inventory->slots[static_cast<std::size_t>(slot)];
        }
        return nullptr;
    }

    InventoryRequest InventoryScreen::Update(const InventoryInput& input, const InventoryView& view, Vector2 screen)
    {
        mouse = input.mouse;
        if (!open || view.inventory == nullptr)
        {
            return {};
        }
        using Kind = InventoryRequest::Kind;
        if (reading)
        {
            if (input.toggle)
            {
                return { Kind::Close };
            }
            if (input.back || input.clicked)
            {
                reading = false; // Put away; still looking through the inventory
            }
            return {};
        }
        if (input.toggle || input.back)
        {
            return { Kind::Close };
        }

        const Inventory& inventory = *view.inventory;
        // The wheel moves the slots a row a notch (up: towards the top).
        scroll -= static_cast<int>(std::lround(input.wheel));
        const InventoryLayout layout = Arrange(static_cast<int>(inventory.slots.size()), LootCount(view), screen, scroll);
        scroll = layout.scroll;
        const auto holds = [&](int slot) {
            const ItemStack* stack = StackAt(view, slot);
            if (IsFitted(slot))
            {
                return (view.fitted & (1u << static_cast<unsigned>(FittedSlot - slot))) != 0;
            }
            return slot == WeaponSlot ? inventory.weapon != InvalidItem : stack != nullptr && stack->item != InvalidItem;
        };
        hovered = SlotAt(layout, mouse);

        if (input.clicked && CheckCollisionPointRec(mouse, layout.help))
        {
            showHelp = !showHelp;
            return {};
        }
        if (input.clicked)
        {
            if (const ItemDefinition* chosen = SelectedItem(view))
            {
                if (IsFitted(selected))
                {
                    // Something fitted to the weapon: either button takes it off.
                    if (CheckCollisionPointRec(mouse, layout.drop) || CheckCollisionPointRec(mouse, layout.use))
                    {
                        const int kind = FittedSlot - selected;
                        selected = NoSlot;
                        return { Kind::Detach, -1, kind };
                    }
                }
                else if (CheckCollisionPointRec(mouse, layout.drop))
                {
                    return selected == WeaponSlot ? InventoryRequest{ Kind::DropWeapon } : InventoryRequest{ Kind::Drop, selected };
                }
                if (selected == WeaponSlot && CheckCollisionPointRec(mouse, layout.use))
                {
                    return { Kind::Stow, -1, -1 };
                }
                if (chosen->kind == ItemKind::Document && CheckCollisionPointRec(mouse, layout.read))
                {
                    reading = true;
                    return {};
                }
                if (CanUse(view, selected) && CheckCollisionPointRec(mouse, layout.use))
                {
                    const bool toWeapon = chosen->kind == ItemKind::Weapon || chosen->kind == ItemKind::Attachment;
                    return { toWeapon ? Kind::ToWeapon : Kind::Use, selected, -1 };
                }
            }
            if (holds(hovered))
            {
                // Twice quickly, while searching something: straight across.
                if (view.loot != nullptr && hovered != WeaponSlot && !IsFitted(hovered) && hovered == lastClicked &&
                    input.time - lastClickTime <= DoubleClick)
                {
                    lastClicked = NoSlot;
                    return { Kind::Transfer, hovered };
                }
                lastClicked = hovered;
                lastClickTime = input.time;
                pressed = hovered;
                pressedAt = mouse;
                selected = hovered;
            }
            else if (!CheckCollisionPointRec(mouse, layout.details))
            {
                selected = NoSlot;
            }
        }
        if (pressed != NoSlot && input.held && Vector2Distance(mouse, pressedAt) > DragStart * layout.scale)
        {
            dragging = true;
        }
        if (input.released || !input.held)
        {
            InventoryRequest request;
            if (pressed != NoSlot && dragging)
            {
                const int part = view.hasBody ? PartAt(layout, mouse) : -1;
                const auto carried = [](int slot) { return slot >= 0 && !IsLoot(slot); };
                if (IsFitted(pressed))
                {
                    // Dragged off the weapon: back into the inventory.
                    if (!IsFitted(hovered) && hovered != WeaponSlot)
                    {
                        request = { Kind::Detach, -1, FittedSlot - pressed };
                    }
                }
                else if (carried(pressed) && (hovered == WeaponSlot || IsFitted(hovered)))
                {
                    request = { Kind::ToWeapon, pressed, -1 };
                }
                else if (pressed == WeaponSlot && carried(hovered))
                {
                    request = { Kind::Stow, -1, hovered };
                }
                else if (pressed != WeaponSlot && hovered != WeaponSlot && !IsFitted(hovered) && hovered != NoSlot && hovered != pressed)
                {
                    request = { Kind::Move, pressed, hovered };
                    selected = hovered;
                }
                else if (part >= 0 && CanUse(view, pressed))
                {
                    // Onto the body: used there (food and drink: just used).
                    const ItemDefinition* item = view.items->Find(StackAt(view, pressed)->item);
                    request = item->kind == ItemKind::Weapon || item->kind == ItemKind::Attachment
                                  ? InventoryRequest{ Kind::ToWeapon, pressed, -1 }
                                  : InventoryRequest{ Kind::Use, pressed, item->kind == ItemKind::Medical ? part : -1 };
                }
                else if (!OnScreenParts(layout, mouse))
                {
                    request = pressed == WeaponSlot ? InventoryRequest{ Kind::DropWeapon } : InventoryRequest{ Kind::Drop, pressed };
                }
            }
            pressed = NoSlot;
            dragging = false;
            return request;
        }
        return {};
    }

    void InventoryScreen::Draw(const InventoryView& view) const
    {
        if (!open || view.inventory == nullptr || view.items == nullptr)
        {
            return;
        }
        const Inventory& inventory = *view.inventory;
        const ItemDefinitions& items = *view.items;
        const Vector2 screen{ static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) };
        const InventoryLayout layout = Arrange(static_cast<int>(inventory.slots.size()), LootCount(view), screen, scroll);
        const float scale = layout.scale;
        const auto icon = [&](ItemID item) { return view.icon ? view.icon(item) : nullptr; };
        const int smallSize = FontSize(15.0f, scale);
        const int captionSize = FontSize(13.0f, scale);
        const auto box = [&](Rectangle bounds, bool hover, bool chosen) {
            DrawRectangleRec(bounds, hover ? BoxHoverColor : BoxColor);
            DrawRectangleLinesEx(bounds, chosen ? 2.0f : 1.0f, chosen ? SelectedColor : EdgeColor);
        };

        DrawRectangle(0, 0, static_cast<int>(screen.x), static_cast<int>(screen.y), Dim);

        // The weapon in the hands.
        const ItemDefinition* weapon = items.Find(inventory.weapon);
        const bool weaponDragged = dragging && pressed == WeaponSlot;
        box(layout.weapon, hovered == WeaponSlot && weapon != nullptr, selected == WeaponSlot && weapon != nullptr);
        const float inset = 8.0f * scale;
        if (weapon != nullptr)
        {
            const float textWidth = layout.weapon.width * 0.4f;
            const Rectangle picture{ layout.weapon.x + inset, layout.weapon.y + inset, layout.weapon.width - textWidth - 2.0f * inset,
                                     layout.weapon.height - 2.0f * inset };
            DrawIcon(icon(weapon->id), picture, weaponDragged ? Fade(WHITE, 0.3f) : WHITE);
            const int nameSize = FontSize(16.0f, scale);
            const float textX = picture.x + picture.width + inset;
            float textY = layout.weapon.y + layout.weapon.height * 0.5f - static_cast<float>(nameSize);
            for (const std::string& line : Wrap(weapon->name, nameSize, textWidth - inset))
            {
                DrawShadowed(line.c_str(), textX, textY, nameSize, TextColor);
                textY += static_cast<float>(nameSize) + 3.0f * scale;
            }
            const std::string loaded = view.chambered ? std::format("{} + 1 loaded", view.magazine) : std::format("{} loaded", view.magazine);
            DrawShadowed(loaded.c_str(), textX, textY + 2.0f * scale, smallSize, FaintColor);
        }

        // What is fitted to it: a sight, a suppressor.
        box(layout.second, false, false);
        for (std::size_t i = 0; i < layout.fitted.size(); ++i)
        {
            const int slot = FittedSlot - static_cast<int>(i);
            const bool there = weapon != nullptr && (view.fitted & (1u << i)) != 0;
            box(layout.fitted[i], there && hovered == slot, there && selected == slot);
            if (there)
            {
                DrawIcon(icon(view.attachmentItems[i]), Inset(layout.fitted[i], 5.0f * scale),
                         dragging && pressed == slot ? Fade(WHITE, 0.3f) : WHITE);
            }
        }

        // The body: each part coloured by its health, and what is wrong.
        int hoveredPart = -1;
        if (view.hasBody)
        {
            DrawBodyFigure(view.body, layout.body.x, layout.body.y, layout.bodyScale, 1.0f, static_cast<float>(GetTime()));
            float y = layout.body.y + BodyFigureHeight * layout.bodyScale + 14.0f * scale;
            const std::string total = std::format("Health {:.0f} / {:.0f}", std::ceil(view.health), view.maxHealth);
            const float middle = layout.body.x + BodyFigureWidth * layout.bodyScale * 0.5f;
            const int totalSize = FontSize(17.0f, scale);
            DrawShadowed(total.c_str(), middle - static_cast<float>(MeasureUiText(total.c_str(), totalSize)) * 0.5f, y, totalSize, TextColor);
            y += static_cast<float>(totalSize) + 6.0f * scale;
            if (view.needs.shown)
            {
                const std::string needs = std::format("Energy {:.0f}    Water {:.0f}", std::ceil(view.needs.energy), std::ceil(view.needs.hydration));
                DrawShadowed(needs.c_str(), middle - static_cast<float>(MeasureUiText(needs.c_str(), smallSize)) * 0.5f, y, smallSize, FaintColor);
                y += static_cast<float>(smallSize) + 8.0f * scale;
            }
            std::vector<std::pair<std::string, Color>> conditions = BodyConditions(view.body);
            for (auto& line : NeedsConditions(view.needs))
            {
                conditions.push_back(std::move(line));
            }
            for (const auto& [line, colour] : conditions)
            {
                DrawShadowed(line.c_str(), middle - static_cast<float>(MeasureUiText(line.c_str(), captionSize)) * 0.5f, y, captionSize, colour);
                y += static_cast<float>(captionSize) + 4.0f * scale;
            }
            hoveredPart = PartAt(layout, mouse);
        }

        // The slots, and what is being searched.
        const int countSize = FontSize(16.0f, scale);
        const auto drawSlots = [&](const std::vector<Rectangle>& bounds, int first, Color colour) {
            for (std::size_t i = 0; i < bounds.size(); ++i)
            {
                if (bounds[i].width <= 0.0f)
                {
                    continue; // Scrolled out of sight
                }
                const int index = first + static_cast<int>(i);
                const ItemStack* stack = StackAt(view, index);
                const ItemDefinition* item = stack != nullptr ? items.Find(stack->item) : nullptr;
                DrawRectangleRec(bounds[i], hovered == index && item != nullptr ? BoxHoverColor : colour);
                const bool chosen = selected == index && item != nullptr;
                DrawRectangleLinesEx(bounds[i], chosen ? 2.0f : 1.0f, chosen ? SelectedColor : EdgeColor);
                if (item == nullptr)
                {
                    continue;
                }
                const bool dragged = dragging && pressed == index;
                DrawIcon(icon(item->id), Inset(bounds[i], 7.0f * scale), dragged ? Fade(WHITE, 0.3f) : WHITE);
                if (index == view.usingSlot)
                {
                    // Being used: a bar fills along the bottom.
                    const Rectangle bar{ bounds[i].x + 4.0f * scale, bounds[i].y + bounds[i].height - 8.0f * scale,
                                         bounds[i].width - 8.0f * scale, 4.0f * scale };
                    DrawRectangleRec(bar, Color{ 0, 0, 0, 160 });
                    DrawRectangleRec({ bar.x, bar.y, bar.width * std::clamp(view.useProgress, 0.0f, 1.0f), bar.height }, SelectedColor);
                }
                if (item->stackSize > 1 || stack->quantity > 1)
                {
                    const std::string count = std::to_string(stack->quantity);
                    DrawShadowed(count.c_str(),
                                 bounds[i].x + bounds[i].width - 6.0f * scale - static_cast<float>(MeasureUiText(count.c_str(), countSize)),
                                 bounds[i].y + bounds[i].height - 4.0f * scale - static_cast<float>(countSize), countSize, TextColor);
                }
            }
        };
        drawSlots(layout.slots, 0, BoxColor);
        drawSlots(layout.loot, LootSlot, LootBoxColor);
        if (layout.rows > layout.visibleRows)
        {
            // More rows than are seen: a bar beside them, as long as the part shown.
            const Rectangle track{ layout.grid.x + layout.grid.width + 6.0f * scale, layout.grid.y, 4.0f * scale, layout.grid.height };
            DrawRectangleRec(track, BoxColor);
            const float rows = static_cast<float>(layout.rows);
            DrawRectangleRec({ track.x, track.y + track.height * static_cast<float>(layout.scroll) / rows, track.width,
                               track.height * static_cast<float>(layout.visibleRows) / rows }, EdgeColor);
        }

        // About what is chosen (nothing while nothing is).
        const Rectangle& details = layout.details;
        const float textX = details.x + 12.0f * scale;
        const float textWidth = details.width - 24.0f * scale;
        float textY = details.y + 12.0f * scale;
        const ItemDefinition* chosen = SelectedItem(view);
        if (chosen != nullptr)
        {
            box(details, false, false);
            const int nameSize = FontSize(20.0f, scale);
            for (const std::string& line : Wrap(chosen->name, nameSize, textWidth))
            {
                DrawShadowed(line.c_str(), textX, textY, nameSize, TextColor);
                textY += static_cast<float>(nameSize) + 4.0f * scale;
            }
            textY += 4.0f * scale;
            const int bodySize = FontSize(15.0f, scale);
            for (const std::string& line : Wrap(chosen->description, bodySize, textWidth))
            {
                DrawShadowed(line.c_str(), textX, textY, bodySize, TextColor);
                textY += static_cast<float>(bodySize) + 4.0f * scale;
            }
            textY += 6.0f * scale;
            std::string facts;
            if (selected >= 0 && chosen->stackSize > 1)
            {
                facts = std::format("{} / {}", StackAt(view, selected)->quantity, chosen->stackSize);
            }
            for (const std::string& line : Wrap(facts, captionSize, textWidth))
            {
                DrawUiText(line.c_str(), static_cast<int>(textX), static_cast<int>(textY), captionSize, FaintColor);
                textY += static_cast<float>(captionSize) + 4.0f * scale;
            }
            if (chosen->kind == ItemKind::Document)
            {
                DrawButton(layout.read, "Read", CheckCollisionPointRec(mouse, layout.read), scale);
            }
            else if (CanUse(view, selected))
            {
                DrawButton(layout.use,
                           chosen->kind == ItemKind::Food ? (chosen->energy > 0.0f ? "Eat" : "Drink")
                           : chosen->kind == ItemKind::Weapon ? "Take in hand" : chosen->kind == ItemKind::Attachment ? "Fit" : "Use",
                           CheckCollisionPointRec(mouse, layout.use), scale);
            }
            else if (selected == WeaponSlot)
            {
                DrawButton(layout.use, "Put away", CheckCollisionPointRec(mouse, layout.use), scale);
            }
            DrawButton(layout.drop, IsFitted(selected) ? "Take off" : selected == WeaponSlot ? "Put down" : "Drop",
                       CheckCollisionPointRec(mouse, layout.drop), scale);
        }

        // Help, behind a small button in the corner.
        const bool overHelp = CheckCollisionPointRec(mouse, layout.help);
        DrawRectangleRec(layout.help, overHelp || showHelp ? BoxHoverColor : BoxColor);
        DrawRectangleLinesEx(layout.help, 1.0f, EdgeColor);
        const int helpSize = FontSize(16.0f, scale);
        DrawUiText("?", static_cast<int>(layout.help.x + (layout.help.width - static_cast<float>(MeasureUiText("?", helpSize))) * 0.5f),
                   static_cast<int>(layout.help.y + (layout.help.height - static_cast<float>(helpSize)) * 0.5f), helpSize, TextColor);
        if (showHelp)
        {
            constexpr std::array<const char*, 9> Lines{ "Click: see what it is", "Drag onto a slot: move", "Mouse wheel: more slots", "Double-click: move across (searching)",
                                                        "Drag onto the body: use it there", "Drag onto the weapon: take in hand, or fit",
                                                        "1, 2, 3: rifle, pistol, knife", "Drag into the clear: drop", "Tab or Esc: close" };
            float width = 0.0f;
            for (const char* line : Lines)
            {
                width = std::max(width, static_cast<float>(MeasureUiText(line, captionSize)));
            }
            const float lineHeight = static_cast<float>(captionSize) + 5.0f * scale;
            const Rectangle panel{ layout.help.x + layout.help.width + 8.0f * scale,
                                   layout.help.y + layout.help.height - lineHeight * Lines.size() - 12.0f * scale,
                                   width + 20.0f * scale, lineHeight * Lines.size() + 12.0f * scale };
            DrawRectangleRec(panel, BoxColor);
            DrawRectangleLinesEx(panel, 1.0f, EdgeColor);
            float y = panel.y + 7.0f * scale;
            for (const char* line : Lines)
            {
                DrawUiText(line, static_cast<int>(panel.x + 10.0f * scale), static_cast<int>(y), captionSize, FaintColor);
                y += lineHeight;
            }
        }

        // A body part under the mouse: its name and health.
        if (hoveredPart >= 0 && !dragging)
        {
            const HudBodyPart& part = view.body[static_cast<std::size_t>(hoveredPart)];
            std::string label = std::format("{}: {:.0f} / {:.0f}", BodyPartText(static_cast<std::size_t>(hoveredPart)),
                                            std::ceil(part.health), part.maxHealth);
            label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
            const int size = FontSize(15.0f, scale);
            const float width = static_cast<float>(MeasureUiText(label.c_str(), size)) + 16.0f * scale;
            const Rectangle tip{ mouse.x + 14.0f * scale, mouse.y + 10.0f * scale, width, static_cast<float>(size) + 12.0f * scale };
            DrawRectangleRec(tip, Color{ 16, 18, 16, 235 });
            DrawRectangleLinesEx(tip, 1.0f, EdgeColor);
            DrawUiText(label.c_str(), static_cast<int>(tip.x + 8.0f * scale), static_cast<int>(tip.y + 6.0f * scale), size, TextColor);
        }

        // What is being dragged, under the mouse.
        if (dragging && pressed != NoSlot)
        {
            const ItemID item = pressed == WeaponSlot ? inventory.weapon
                                : IsFitted(pressed) ? view.attachmentItems[static_cast<std::size_t>(FittedSlot - pressed)]
                                : StackAt(view, pressed)->item;
            const float size = Slot * scale;
            const float width = pressed == WeaponSlot ? size * WeaponAspect * 0.8f : size;
            DrawIcon(icon(item), { mouse.x - width * 0.5f, mouse.y - size * 0.5f, width, size }, Fade(WHITE, 0.85f));
            if (!OnScreenParts(layout, mouse))
            {
                const char* drop = pressed == WeaponSlot ? "Put down" : "Drop";
                DrawShadowed(drop, mouse.x - static_cast<float>(MeasureUiText(drop, smallSize)) * 0.5f, mouse.y + size * 0.5f, smallSize,
                             TextColor);
            }
        }

        // A document being read: on paper, over everything.
        if (reading && chosen != nullptr)
        {
            const float padding = 20.0f * scale;
            DrawRectangle(0, 0, static_cast<int>(screen.x), static_cast<int>(screen.y), Color{ 0, 0, 0, 120 });
            const int size = FontSize(18.0f, scale);
            const float width = std::min(560.0f * scale, screen.x - 40.0f);
            const std::vector<std::string> lines = Wrap(chosen->text, size, width - 2.0f * padding);
            const float lineHeight = static_cast<float>(size) + 6.0f * scale;
            const float height = padding * 2.5f + 30.0f * scale + lineHeight * static_cast<float>(lines.size());
            const Rectangle paper{ std::round((screen.x - width) * 0.5f), std::round((screen.y - height) * 0.5f), width, height };
            DrawRectangleRec(paper, PaperColor);
            DrawRectangleLinesEx(paper, 1.0f, InkColor);
            float y = paper.y + padding;
            DrawUiText(chosen->name.c_str(), static_cast<int>(paper.x + padding), static_cast<int>(y), FontSize(20.0f, scale), InkColor);
            y += 30.0f * scale + padding * 0.5f;
            for (const std::string& line : lines)
            {
                DrawUiText(line.c_str(), static_cast<int>(paper.x + padding), static_cast<int>(y), size, InkColor);
                y += lineHeight;
            }
        }
    }
}
