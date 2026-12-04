#include "WindowsText.h"

#include <format>

namespace tagnotes {

std::wstring WindowsText::noteCount(size_t count) const {
    const wchar_t* noun = count == 1 ? L"note" : L"notes";
    if (language == UiLanguage::russian) {
        const auto last = count % 10;
        const auto lastTwo = count % 100;
        noun = L"заметок";
        if (lastTwo < 11 || lastTwo > 14) {
            if (last == 1) noun = L"заметка";
            if (last >= 2 && last <= 4) noun = L"заметки";
        }
    }
    return std::to_wstring(count) + L" " + noun;
}

std::wstring WindowsText::deletionMessage(std::wstring_view title) const {
    return std::vformat((*this)(strings::willDelete), std::make_wformat_args(title));
}

const WindowsText& windowsText() {
    static const WindowsText text(GetUserDefaultUILanguage());
    return text;
}

} // namespace tagnotes
