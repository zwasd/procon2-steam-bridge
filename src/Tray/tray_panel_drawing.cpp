#include "tray_panel_impl.h"

#include "panel_layout.h"
#include "panel_theme.h"
#include "tray_panel.h"
#include "tray_picture.h"

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>

#include <winrt/base.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <format>
#include <string>

// How the panel looks.
namespace switch2::tray
{
namespace
{

constexpr float kBatteryWidth = 68.0F; // With its percentage.

const char* BatterySymbol(const PanelBattery& battery)
{
    static constexpr std::array<const char*, 11> kLevels{"\uE850", "\uE851", "\uE852", "\uE853",
                                                         "\uE854", "\uE855", "\uE856", "\uE857",
                                                         "\uE858", "\uE859", "\uE83F"};
    static constexpr std::array<const char*, 11> kCharging{"\uE85A", "\uE85B", "\uE85C", "\uE85D",
                                                           "\uE85E", "\uE85F", "\uE860", "\uE861",
                                                           "\uE862", "\uE83E", "\uEA93"};
    const std::size_t level = std::min((battery.percent + 5U) / 10U, 10U);
    return battery.charging ? kCharging.at(level) : kLevels.at(level);
}

const char* ButtonSymbol(PanelPart part)
{
    switch (part)
    {
    case PanelPart::BackButton:
        return "\uE72B";
    case PanelPart::RefreshButton:
        return "\uE72C";
    case PanelPart::StopButton:
        return "\uE71A";
    case PanelPart::EditButton:
        return "\uE70F";
    case PanelPart::DeleteButton:
        return "\uE74D";
    default:
        return "";
    }
}

D2D1_RECT_F ToRect(const PanelRect& place)
{
    return D2D1::RectF(place.left, place.top, place.right, place.bottom);
}

} // namespace

winrt::com_ptr<IDWriteTextFormat> TrayPanel::Impl::MakeFont(float size, DWRITE_FONT_WEIGHT weight,
                                                            const wchar_t* family) const
{
    winrt::com_ptr<IDWriteTextFormat> font;
    winrt::check_hresult(writer->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                                  DWRITE_FONT_STRETCH_NORMAL, size, L"",
                                                  font.put()));
    winrt::check_hresult(font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER));
    return font;
}

void TrayPanel::Impl::CutOff(IDWriteTextFormat* font) const
{
    winrt::com_ptr<IDWriteInlineObject> dots;
    winrt::check_hresult(writer->CreateEllipsisTrimmingSign(font, dots.put()));
    const DWRITE_TRIMMING trimming{.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER};
    winrt::check_hresult(font->SetTrimming(&trimming, dots.get()));
    winrt::check_hresult(font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));
}

ID2D1Brush* TrayPanel::Impl::Brush(const D2D1_COLOR_F& colour) const
{
    brush->SetColor(colour);
    return brush.get();
}

void TrayPanel::Impl::DrawLabel(const PanelItem& item, IDWriteTextFormat* font,
                                const D2D1_COLOR_F& colour, bool centred) const
{
    const auto text = winrt::to_hstring(item.text);
    winrt::check_hresult(font->SetTextAlignment(centred ? DWRITE_TEXT_ALIGNMENT_CENTER
                                                        : DWRITE_TEXT_ALIGNMENT_LEADING));
    target->DrawText(text.c_str(), text.size(), font, ToRect(item.place), Brush(colour),
                     D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void TrayPanel::Impl::DrawHover(const PanelItem& item) const
{
    if (item.place.Contains(mouseX, mouseY))
    {
        target->FillRoundedRectangle(D2D1::RoundedRect(ToRect(item.place), 4.0F, 4.0F),
                                     Brush(theme.hover));
    }
}

void TrayPanel::Impl::DrawIcon(const PanelItem& item) const
{
    if (item.command)
    {
        DrawHover(item);
    }
    auto picture = item;
    picture.text = ButtonSymbol(item.part);
    DrawLabel(picture, iconFont.get(), item.command ? theme.text : theme.faint, true);
}

void TrayPanel::Impl::DrawFrame(const PanelItem& item, const D2D1_COLOR_F& inside,
                                const D2D1_COLOR_F& edge) const
{
    const auto frame = D2D1::RoundedRect(ToRect(item.place), 4.0F, 4.0F);
    target->FillRoundedRectangle(frame, Brush(inside));
    target->DrawRoundedRectangle(frame, Brush(edge));
}

void TrayPanel::Impl::DrawProgress(const PanelItem& item) const
{
    auto part = item.place;
    // Also with animations turned off in Windows, because it shows that the search still runs.
    if (moves)
    {
        const auto [left, right] = MovingPartOf(item, std::chrono::milliseconds(GetTickCount64()));
        part.left = left;
        part.right = right;
    }
    target->FillRectangle(ToRect(part), Brush(theme.accent));
}

void TrayPanel::Impl::DrawBattery(const PanelBattery& battery, const PanelRect& row) const
{
    const auto& colour = battery.low ? theme.warning : theme.text;
    PanelItem label{.place = {.left = row.right - kBatteryWidth,
                              .top = row.top,
                              .right = row.right - 40.0F,
                              .bottom = row.bottom},
                    .text = BatterySymbol(battery)};
    DrawLabel(label, iconFont.get(), colour, true);
    label.place.left = label.place.right;
    label.place.right = row.right - 4.0F;
    label.text = std::format("{}%", battery.percent);
    DrawLabel(label, smallFont.get(), colour, true);
}

float TrayPanel::Impl::WidthOf(const std::string& text, IDWriteTextFormat* font) const
{
    const auto wide = winrt::to_hstring(text);
    winrt::com_ptr<IDWriteTextLayout> layout;
    winrt::check_hresult(
        writer->CreateTextLayout(wide.c_str(), wide.size(), font, kPanelWidth, 0.0F, layout.put()));
    DWRITE_TEXT_METRICS metrics{};
    winrt::check_hresult(layout->GetMetrics(&metrics));
    return metrics.width;
}

void TrayPanel::Impl::DrawRow(const PanelItem& item) const
{
    if (item.command)
    {
        DrawHover(item);
    }
    const auto& place = item.place;
    const float middle = (place.top + place.bottom) / 2.0F;
    target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(place.left + 14.0F, middle), 5.0F, 5.0F),
                        Brush(FromRgb(ToRgb(item.colour))));
    if (item.battery)
    {
        DrawBattery(*item.battery, place);
    }
    constexpr float kNameHeight = 19.0F;
    constexpr float kLineHeight = 15.0F;
    const float height = kNameHeight + (item.addressLine.empty() ? 0.0F : kLineHeight) +
                         (item.detail.empty() ? 0.0F : kLineHeight);
    const float top = middle - (height / 2.0F);
    PanelItem line{.place = {.left = place.left + 30.0F,
                             .top = top,
                             .right = place.right - (item.battery ? kBatteryWidth : 4.0F),
                             .bottom = top + kNameHeight},
                   .text = item.text};
    DrawLabel(line, nameFont.get(), theme.text);
    if (!item.note.empty())
    {
        auto note = line;
        note.text = item.note;
        note.place.left += WidthOf(item.text, nameFont.get()) + 6.0F;
        DrawLabel(note, smallFont.get(), theme.faint);
    }
    const auto drawNext = [&](const std::string& text, const D2D1_COLOR_F& colour) {
        if (!text.empty())
        {
            line.place.top = line.place.bottom;
            line.place.bottom += kLineHeight;
            line.text = text;
            DrawLabel(line, smallFont.get(), colour);
        }
    };
    drawNext(item.addressLine, theme.faint);
    drawNext(item.detail, item.on ? theme.warning : theme.faint);
}

void TrayPanel::Impl::DrawSwitch(const PanelItem& item) const
{
    DrawLabel(item, textFont.get(), theme.text);
    const float middle = (item.place.top + item.place.bottom) / 2.0F;
    const auto frame = D2D1::RoundedRect(
        D2D1::RectF(item.place.right - 40.0F, middle - 10.0F, item.place.right, middle + 10.0F),
        10.0F, 10.0F);
    if (item.on)
    {
        target->FillRoundedRectangle(frame, Brush(theme.accent));
    }
    else
    {
        target->DrawRoundedRectangle(frame, Brush(theme.faint));
    }
    const float x = item.on ? item.place.right - 10.0F : item.place.right - 30.0F;
    target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, middle), 6.0F, 6.0F),
                        Brush(item.on ? theme.onAccent : theme.faint));
}

void TrayPanel::Impl::DrawSlider(const PanelItem& item) const
{
    const auto [left, right] = RangeOf(item);
    const float middle = (item.place.top + item.place.bottom) / 2.0F;
    const float part = item.maximum == 0
                           ? 0.0F
                           : static_cast<float>(item.value) / static_cast<float>(item.maximum);
    const float knob = left + (part * (right - left));
    target->DrawLine(D2D1::Point2F(left, middle), D2D1::Point2F(right, middle), Brush(theme.faint),
                     3.0F);
    target->DrawLine(D2D1::Point2F(left, middle), D2D1::Point2F(knob, middle), Brush(theme.accent),
                     3.0F);
    target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knob, middle), 8.0F, 8.0F),
                        Brush(theme.accent));
}

void TrayPanel::Impl::DrawFocus(const PanelItem& item) const
{
    const auto& place = item.place;
    target->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(place.left - 3.0F, place.top - 1.0F, place.right + 3.0F,
                                      place.bottom + 1.0F),
                          5.0F, 5.0F),
        Brush(theme.text), 2.0F);
}

void TrayPanel::Impl::DrawPlainText(const PanelItem& item) const
{
    switch (item.part)
    {
    case PanelPart::Title:
        DrawLabel(item, titleFont.get(), theme.text);
        break;
    case PanelPart::Name:
        DrawLabel(item, nameFont.get(), theme.text);
        break;
    case PanelPart::CentredText:
        DrawLabel(item, textFont.get(), theme.faint, true);
        break;
    case PanelPart::Heading:
        DrawLabel(item, headingFont.get(), theme.text);
        break;
    case PanelPart::FaintText:
        DrawLabel(item, smallFont.get(), theme.faint);
        break;
    case PanelPart::Warning:
        DrawLabel(item, smallFont.get(), theme.warning);
        break;
    default:
        DrawLabel(item, textFont.get(), theme.text);
        break;
    }
}

void TrayPanel::Impl::Draw(const PanelItem& item) const
{
    switch (item.part)
    {
    case PanelPart::Title:
    case PanelPart::Text:
    case PanelPart::CentredText:
    case PanelPart::FaintText:
    case PanelPart::Heading:
    case PanelPart::Warning:
    case PanelPart::Name:
        DrawPlainText(item);
        break;
    case PanelPart::Row:
        DrawRow(item);
        break;
    case PanelPart::Progress:
        DrawProgress(item);
        break;
    case PanelPart::TextBox:
        DrawFrame(item, theme.control, theme.accent);
        break;
    case PanelPart::BackButton:
    case PanelPart::RefreshButton:
    case PanelPart::StopButton:
    case PanelPart::EditButton:
    case PanelPart::DeleteButton:
        DrawIcon(item);
        break;
    case PanelPart::SmallButton:
        DrawHover(item);
        DrawLabel(item, smallFont.get(), theme.text, true);
        break;
    case PanelPart::Line:
        target->FillRectangle(ToRect(item.place), Brush(theme.control));
        break;
    case PanelPart::Button: {
        const bool isUnder = item.place.Contains(mouseX, mouseY);
        DrawFrame(item, isUnder ? theme.hover : theme.control, isUnder ? theme.faint : theme.hover);
        DrawLabel(item, textFont.get(), theme.text, true);
        break;
    }
    case PanelPart::Switch:
        DrawSwitch(item);
        break;
    case PanelPart::Slider:
        DrawSlider(item);
        break;
    }
    // The text box has a cursor instead.
    if (focus && item.part != PanelPart::TextBox && &item == FindControl(content, *focus))
    {
        DrawFocus(item);
    }
}

void TrayPanel::Impl::Paint()
{
    PAINTSTRUCT paint{};
    BeginPaint(window, &paint);
    try
    {
        if (!target)
        {
            RECT size{};
            GetClientRect(window, &size);
            winrt::check_hresult(factory->CreateHwndRenderTarget(
                D2D1::RenderTargetProperties(),
                D2D1::HwndRenderTargetProperties(
                    window,
                    D2D1::SizeU(static_cast<UINT32>(size.right), static_cast<UINT32>(size.bottom))),
                target.put()));
            winrt::check_hresult(
                target->CreateSolidColorBrush(D2D1::ColorF(0.0F, 0.0F, 0.0F), brush.put()));
        }
        const auto dpi = static_cast<float>(GetDpiForWindow(window));
        target->SetDpi(dpi, dpi);
        target->BeginDraw();
        target->Clear(theme.background);
        for (const auto& item : content.items)
        {
            Draw(item);
        }
        winrt::check_hresult(target->EndDraw());
    }
    catch (const winrt::hresult_error&)
    {
        // The next update draws it again, with new objects.
        brush = nullptr;
        target = nullptr;
    }
    EndPaint(window, &paint);
}

} // namespace switch2::tray
