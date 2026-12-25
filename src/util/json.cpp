// UTF-8 both ways, and a reader for JSON from the web: it may hold anything, and only what is well formed is taken.
namespace SharedJson {

std::wstring FromUtf8(std::string_view text) {
    const int size = static_cast<int>(text.size());
    std::wstring wide(static_cast<size_t>(std::max(0, MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0))), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), size, wide.data(), static_cast<int>(wide.size()));
    return wide;
}
std::string ToUtf8(std::wstring_view text) {
    const int size = static_cast<int>(text.size());
    std::string narrow(static_cast<size_t>(std::max(0, WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr))), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), size, narrow.data(), static_cast<int>(narrow.size()), nullptr, nullptr);
    return narrow;
}

constexpr std::string_view kInNumbers = "+-0123456789.eE";
// All of `text` as a number, or nothing.
std::optional<double> ToNumber(std::string_view text) {
    if (text.empty() || text.find_first_not_of(kInNumbers) != text.npos) return std::nullopt;
    const std::string digits(text);
    char* end = nullptr;
    const double number = strtod(digits.c_str(), &end);
    if (end != digits.c_str() + digits.size()) return std::nullopt;
    return number;
}

// One value. Asked for something it isn't, it answers with nothing: no field is ever taken for granted.
class Json {
   public:
    using Array = std::vector<Json>;
    using Object = std::vector<std::pair<std::string, Json>>;
    std::variant<std::monostate, bool, double, std::string, Array, Object> value;

    bool IsObject() const { return std::holds_alternative<Object>(value); }
    const Json* Get(std::string_view name) const {
        if (const Object* fields = std::get_if<Object>(&value)) {
            for (const auto& [key, field] : *fields) if (key == name) return &field;
        }
        return nullptr;
    }
    // The items of a list; of anything else none.
    std::span<const Json> Items() const {
        const Array* items = std::get_if<Array>(&value);
        return items ? std::span<const Json>(*items) : std::span<const Json>();
    }
    std::span<const Json> Items(std::string_view name) const {
        const Json* field = Get(name);
        return field ? field->Items() : std::span<const Json>();
    }
    const Json* First(std::string_view name) const {
        const auto items = Items(name);
        return items.empty() ? nullptr : &items.front();
    }
    std::string Str(std::string_view name) const {
        const Json* field = Get(name);
        const std::string* text = field ? std::get_if<std::string>(&field->value) : nullptr;
        return text ? *text : std::string();
    }
    bool True(std::string_view name) const {
        const Json* field = Get(name);
        const bool* yes = field ? std::get_if<bool>(&field->value) : nullptr;
        return yes && *yes;
    }
    // Also one that is written as a text, "17", as long as it is from `least` to `most`.
    std::optional<double> Number(std::string_view name, double least, double most) const {
        const Json* field = Get(name);
        if (!field) return std::nullopt;
        std::optional<double> number;
        if (const double* plain = std::get_if<double>(&field->value)) number = *plain;
        else if (const std::string* text = std::get_if<std::string>(&field->value)) number = ToNumber(*text);
        return number && *number >= least && *number <= most ? number : std::nullopt;
    }
};

class JsonReader {
   public:
    explicit JsonReader(std::string_view text) : rest_(text) {}
    // Nothing may follow the value.
    std::optional<Json> Read() {
        Json root;
        if (!Value(root, 0)) return std::nullopt;
        SkipSpace();
        if (!rest_.empty()) return std::nullopt;
        return root;
    }

   private:
    static constexpr int kDeepest = 16;
    // Real answers have a few thousand. "[[],[],[]..." would take a hundred times its own size in memory.
    static constexpr int kMostValues = 200000;

    void SkipSpace() { rest_.remove_prefix(std::min(rest_.find_first_not_of(" \t\r\n"), rest_.size())); }
    bool Take(std::string_view word) {
        if (!rest_.starts_with(word)) return false;
        rest_.remove_prefix(word.size());
        return true;
    }
    bool TakeSign(std::string_view sign) {
        SkipSpace();
        return Take(sign);
    }

    bool Value(Json& out, int depth) {
        if (depth > kDeepest || ++values_ > kMostValues) return false;
        if (TakeSign("{")) {
            Json::Object& fields = out.value.emplace<Json::Object>();
            return List("}", [&] {
                auto& [name, field] = fields.emplace_back();
                return TakeSign("\"") && Text(name) && TakeSign(":") && Value(field, depth + 1);
            });
        }
        if (Take("[")) {
            Json::Array& items = out.value.emplace<Json::Array>();
            return List("]", [&] { return Value(items.emplace_back(), depth + 1); });
        }
        if (Take("\"")) return Text(out.value.emplace<std::string>());
        if (Take("null")) return true;
        if (const bool yes = Take("true"); yes || Take("false")) {
            out.value = yes;
            return true;
        }
        const std::string_view digits = rest_.substr(0, rest_.find_first_not_of(kInNumbers));
        const auto number = ToNumber(digits);
        if (!number) return false;
        rest_.remove_prefix(digits.size());
        out.value = *number;
        return true;
    }
    // What is between the brackets, with commas between.
    template <class One>
    bool List(std::string_view end, One&& one) {
        if (TakeSign(end)) return true;
        do {
            if (!one()) return false;
        } while (TakeSign(","));
        return TakeSign(end);
    }

    // The quote before it has been taken.
    bool Text(std::string& out) {
        for (;;) {
            const size_t plain = rest_.find_first_of("\"\\");
            if (plain == rest_.npos) return false;
            out += rest_.substr(0, plain);
            rest_.remove_prefix(plain);
            if (Take("\"")) return true;
            rest_.remove_prefix(1);
            if (rest_.empty()) return false;
            const char sign = rest_.front();
            rest_.remove_prefix(1);
            constexpr std::string_view kSigns = "\"\\/bfnrt", kMeant = "\"\\/\b\f\n\r\t";
            if (const size_t at = kSigns.find(sign); at != kSigns.npos) {
                out += kMeant[at];
                continue;
            }
            if (sign != 'u') return false;
            const auto unit = Hex();
            if (!unit || !Character(*unit, out)) return false;
        }
    }
    // What doesn't fit in one unit comes as two. A half on its own becomes a "?" in a box, and so does a zero.
    bool Character(wchar_t unit, std::string& out) {
        const std::string_view after = rest_;
        if (IS_HIGH_SURROGATE(unit) && Take("\\u")) {
            const auto second = Hex();
            if (!second) return false;
            if (IS_LOW_SURROGATE(*second)) {
                const wchar_t both[] = {unit, *second};
                out += ToUtf8(std::wstring_view(both, 2));
                return true;
            }
            rest_ = after;
        }
        if (unit == 0 || IS_HIGH_SURROGATE(unit) || IS_LOW_SURROGATE(unit)) unit = 0xFFFD;
        out += ToUtf8(std::wstring_view(&unit, 1));
        return true;
    }
    std::optional<wchar_t> Hex() {
        unsigned unit = 0;
        const char* const at = rest_.data();
        if (rest_.size() < 4 || std::from_chars(at, at + 4, unit, 16).ptr != at + 4) return std::nullopt;
        rest_.remove_prefix(4);
        return static_cast<wchar_t>(unit);
    }

    std::string_view rest_;
    int values_ = 0;
};

std::optional<Json> ParseJson(std::string_view text) { return JsonReader(text).Read(); }

}  // namespace SharedJson
