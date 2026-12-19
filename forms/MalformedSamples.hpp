#ifndef LAZCPP_LAB_MALFORMED_SAMPLES_HPP
#define LAZCPP_LAB_MALFORMED_SAMPLES_HPP

#include <string>
#include <vector>

namespace lab {

struct MalformedSample {
    const char *name;
    std::string data;
};

inline std::vector<MalformedSample> getMalformedLfmSamples() {
    std::vector<MalformedSample> samples;
    samples.push_back({"empty", ""});
    samples.push_back({"whitespace_only", "   \r\n\t  \n"});
    samples.push_back({"truncated_header", "object BrokenForm: TFo"});
    samples.push_back({"missing_end", "object MissingEnd: TForm\n  Caption = 'Hello'\n  object B1: TButton\n    Caption = 'X'\n"});
    samples.push_back({"unknown_class", "object BadClsForm: TForm\n  object X: TCompletelyNonExistentWidget999\n    Left = 10\n  end\nend\n"});
    samples.push_back({"bad_enum", "object BadEnumForm: TForm\n  object P: TPanel\n    Align = alNotARealAlignEnum\n  end\nend\n"});
    samples.push_back({"bad_int_type", "object BadIntForm: TForm\n  ClientWidth = 'NotANumber'\nend\n"});
    samples.push_back({"unterminated_string", "object UntermStr: TForm\n  Caption = 'Never closed string\nend\n"});
    samples.push_back({"invalid_syntax_tokens", "object ???: TForm\n  === @@@ ###\nend\n"});
    samples.push_back({"binary_garbage", std::string("\x00\x01\x02\xFF\xFE\xFD\x89PNG\r\n\x1a\nBAD", 18)});
    samples.push_back({"tpf0_truncated", std::string("TPF0\x05TForm\x00\xFF", 12)});

    // Deeply nested malformed object hierarchy (unclosed)
    std::string deep;
    deep.reserve(4096);
    deep += "object DeepForm: TForm\n";
    for (int i = 0; i < 64; ++i) {
        deep += "  object P" + std::to_string(i) + ": TPanel\n";
    }
    samples.push_back({"deep_unclosed_64", std::move(deep)});

    // Very long property line with invalid value
    std::string longLine = "object LongLineForm: TForm\n  Caption = '" + std::string(16384, 'A') + "\nend\n";
    samples.push_back({"long_unterminated_16k", std::move(longLine)});

    // LAB-18 regressions: upstream LRSObjectTextToBinary infinite loops
    samples.push_back({"unclosed_list_with_end",
                       "object SeedF: TForm\n  Width = #00\n  Height = 200\n  object B1: TButton\n    Caption =('hi'\n (end\nend\n"});
    samples.push_back({"object_end_loop", "object end\n"});
    samples.push_back({"dot_end_in_list", "object DotList: TForm\n  Caption = (.end)\nend\n"});
    samples.push_back({"object_dot_end", "object .end\n"});
    samples.push_back({"unclosed_binary_hex", "object BadHex: TForm\n  Picture.Data = { 012345\nend\n"});

    return samples;
}

} // namespace lab

#endif // LAZCPP_LAB_MALFORMED_SAMPLES_HPP
