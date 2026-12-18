// The NIHON skin's lettering: every printed label of the panel and the MODS drawer in Japanese
// (katakana for the technical terms, kanji for the plain words), set in the system's Japanese
// font. Header only; used by HardwareView.cpp.
#pragma once

#include <juce_graphics/juce_graphics.h>

#include <map>

namespace jp {

inline const juce::String &translate(const juce::String &en)
{
	static const std::map<juce::String, juce::String> t = {
	    {"TUNING", juce::String::fromUTF8("チューニング")}, {"CUT OFF FREQ", juce::String::fromUTF8("カットオフ")},
	    {"RESONANCE", juce::String::fromUTF8("レゾナンス")}, {"ENV MOD", juce::String::fromUTF8("エンベ変調")},
	    {"DECAY", juce::String::fromUTF8("ディケイ")}, {"ACCENT", juce::String::fromUTF8("アクセント")},
	    {"WAVEFORM", juce::String::fromUTF8("波形")}, {"VU", juce::String::fromUTF8("音量")},
	    {"SLOW", juce::String::fromUTF8("遅")}, {"FAST", juce::String::fromUTF8("速")},
	    {"OFF", juce::String::fromUTF8("切")}, {"ON", juce::String::fromUTF8("入")}, {"MAX", juce::String::fromUTF8("最大")},
	    {"PATTERN CLEAR", juce::String::fromUTF8("パターン消去")}, {"RUN", juce::String::fromUTF8("実行")},
	    {"BATTERY", juce::String::fromUTF8("電池")}, {"RUN/STOP", juce::String::fromUTF8("再生/停止")},
	    {"PITCH MODE", juce::String::fromUTF8("音程モード")}, {"FUNCTION", juce::String::fromUTF8("機能")},
	    {"NORMAL", juce::String::fromUTF8("通常")}, {"MODE", juce::String::fromUTF8("モード")},
	    {"PATTERN", juce::String::fromUTF8("パターン")}, {"SELECTOR", juce::String::fromUTF8("選択")},
	    {"C", juce::String::fromUTF8("ド")}, {"C#", juce::String::fromUTF8("ド#")}, {"D", juce::String::fromUTF8("レ")},
	    {"D#", juce::String::fromUTF8("レ#")}, {"E", juce::String::fromUTF8("ミ")}, {"F", juce::String::fromUTF8("ファ")},
	    {"F#", juce::String::fromUTF8("ファ#")}, {"G", juce::String::fromUTF8("ソ")}, {"G#", juce::String::fromUTF8("ソ#")},
	    {"A", juce::String::fromUTF8("ラ")}, {"A#", juce::String::fromUTF8("ラ#")}, {"B", juce::String::fromUTF8("シ")},
	    {"DEL", juce::String::fromUTF8("削除")}, {"INS", juce::String::fromUTF8("挿入")},
	    {"TIME MODE", juce::String::fromUTF8("拍モード")}, {"TRANSPOSE", juce::String::fromUTF8("移調")},
	    {"DOWN", juce::String::fromUTF8("下")}, {"UP", juce::String::fromUTF8("上")},
	    {"SLIDE", juce::String::fromUTF8("スライド")}, {"STEP", juce::String::fromUTF8("ステップ")},
	    {"PATT. SECTION", juce::String::fromUTF8("パターン区間")}, {"BACK", juce::String::fromUTF8("戻る")},
	    {"TAP", juce::String::fromUTF8("タップ")}, {"A DEC", juce::String::fromUTF8("ア減衰")},
	    {"FM DEP", juce::String::fromUTF8("FM深")}, {"FBK", juce::String::fromUTF8("帰還")},
	    {"S ATK", juce::String::fromUTF8("柔立上")}, {"K TRK", juce::String::fromUTF8("鍵追従")},
	    {"OD", juce::String::fromUTF8("歪")}, {"FM", "FM"}, {"MUT", juce::String::fromUTF8("変異")},
	    {"SUB", juce::String::fromUTF8("サブ")}, {"LVL", juce::String::fromUTF8("音量")},
	    {"REL", juce::String::fromUTF8("余韻")}, {"FINE", juce::String::fromUTF8("微調")},
	    {"RATE", juce::String::fromUTF8("速度")}, {"DEPTH", juce::String::fromUTF8("深さ")},
	    {"RATE 1", juce::String::fromUTF8("速度1")}, {"DEPTH 1", juce::String::fromUTF8("深さ1")}, {"RATE 2", juce::String::fromUTF8("速度2")}, {"DEPTH 2", juce::String::fromUTF8("深さ2")},
	    {"ATTACK", juce::String::fromUTF8("立上り")}, {"DELAY", juce::String::fromUTF8("ディレイ")}, {"DLY INT", juce::String::fromUTF8("ディレイ強")},
	    {"PLAY", juce::String::fromUTF8("再生")}, {"WRITE", juce::String::fromUTF8("書込")},
	    {"ATT", juce::String::fromUTF8("立上")}, {"ENV", juce::String::fromUTF8("包絡")},
	    {"FILTER", juce::String::fromUTF8("濾波")}, {"VCA", "VCA"}, {"VEL", juce::String::fromUTF8("強弱")},
	    {"OSC", juce::String::fromUTF8("発振")}, {"VCF", "VCF"}, {"LFO", "LFO"}, {"AMP", juce::String::fromUTF8("増幅")},
	    {"PITCH ENV", juce::String::fromUTF8("音程包絡")}, {"PITCH", juce::String::fromUTF8("音程")}, {"RANDOM", juce::String::fromUTF8("乱数")},
	    {"LFO 2", "LFO 2"},
	    // the switch row
	    {"QUALITY", juce::String::fromUTF8("音質")}, {"FILTER", juce::String::fromUTF8("フィルター")}, {"VCA ATK", juce::String::fromUTF8("音量立上")}, {"ATTACK  PAD SWEEPS", juce::String::fromUTF8("立上　パッド")}, {"VCA ATTACK", juce::String::fromUTF8("音量立上")}, {"VCF ATTACK", juce::String::fromUTF8("音色立上")}, {"VCF ATK", juce::String::fromUTF8("音色立上")}, {"ATK DEST", juce::String::fromUTF8("立上先")}, {"BOTH", juce::String::fromUTF8("両方")}, {"MOD", juce::String::fromUTF8("変調")}, {"VOICES", juce::String::fromUTF8("発音数")}, {"MONO", juce::String::fromUTF8("単音")}, {"POLY", juce::String::fromUTF8("和音")}, {"DRONE", juce::String::fromUTF8("ドローン")},
	    {"SUB SYNC", juce::String::fromUTF8("サブ同期")}, {"SUB OCT", juce::String::fromUTF8("サブ8度")},
	    {"FILTER MODE", juce::String::fromUTF8("濾波方式")}, {"FILTER SLOPE", juce::String::fromUTF8("傾斜")},
	    {"ACCENT SWEEP", juce::String::fromUTF8("アクセント掃引")}, {"ACC MODE", juce::String::fromUTF8("アクセント式")},
	    {"VEL TO", juce::String::fromUTF8("強弱先")}, {"LFO DEST", juce::String::fromUTF8("LFO先")},
	    {"LFO 1 WAVE", juce::String::fromUTF8("LFO1波形")}, {"LFO MODE", juce::String::fromUTF8("LFO方式")},
	    {"LFO2 DEST", juce::String::fromUTF8("LFO2先")}, {"LFO2 WAVE", juce::String::fromUTF8("LFO2波形")},
	    {"LFO2 MODE", juce::String::fromUTF8("LFO2方式")},
	    {"BOTH", juce::String::fromUTF8("両方")}, {"NORM", juce::String::fromUTF8("標準")}, {"EXT", juce::String::fromUTF8("拡張")},
	    {"HI", juce::String::fromUTF8("高")}, {"FREE", juce::String::fromUTF8("自由")}, {"SYNC", juce::String::fromUTF8("同期")},
	    {"SAW", juce::String::fromUTF8("鋸")}, {"SQR", juce::String::fromUTF8("矩")}, {"H", juce::String::fromUTF8("高")},
	    {"N", juce::String::fromUTF8("標")}, {"S", juce::String::fromUTF8("遅")},
	    // the MODS drawer
	    {"EXTENDED VOICE CONTROLS", juce::String::fromUTF8("拡張ボイスコントロール")}, {"CLOSE", juce::String::fromUTF8("閉じる")},
	    {"LFO DESTINATION", juce::String::fromUTF8("LFO送り先")}, {"LFO 2 DESTINATION", juce::String::fromUTF8("LFO2送り先")},
	    {"LFO 2 MODE", juce::String::fromUTF8("LFO2方式")}, {"SUB OCTAVE", juce::String::fromUTF8("サブ・オクターブ")},
	    {"SUB WAVE", juce::String::fromUTF8("サブ波形")}, {"SUB LEVEL", juce::String::fromUTF8("サブ音量")},
	    {"SUB FINE", juce::String::fromUTF8("サブ微調")}, {"FM WAVE", juce::String::fromUTF8("FM波形")},
	    {"KEY TRACK", juce::String::fromUTF8("鍵盤追従")}, {"FILTER FM", juce::String::fromUTF8("フィルターFM")},
	    {"FEEDBACK", juce::String::fromUTF8("フィードバック")}, {"OVERDRIVE", juce::String::fromUTF8("オーバードライブ")},
	    {"MUTATE", juce::String::fromUTF8("ミューテート")}, {"ACCENT DECAY", juce::String::fromUTF8("アクセント減衰")},
	    {"LFO RATE", juce::String::fromUTF8("LFO速度")}, {"LFO DEPTH", juce::String::fromUTF8("LFO深さ")},
	    {"AUX ATTACK", juce::String::fromUTF8("補助立上")}, {"AUX DECAY", juce::String::fromUTF8("補助減衰")},
	    {"AUX FILTER", juce::String::fromUTF8("補助濾波")}, {"AUX VCA", juce::String::fromUTF8("補助VCA")},
	    {"SOFT ATTACK", juce::String::fromUTF8("ソフト立上")}, {"VCA RELEASE", juce::String::fromUTF8("VCA余韻")},
	    {"VELOCITY", juce::String::fromUTF8("ベロシティ")}, {"SLIDE TIME", juce::String::fromUTF8("スライド時間")},
	    {"TM1 TEMPO", juce::String::fromUTF8("TM1 テンポ")}, {"TM2 INT", juce::String::fromUTF8("TM2 内部")},
	    {"TM3 FREQ", juce::String::fromUTF8("TM3 周波数")}, {"TM4 TUNE", juce::String::fromUTF8("TM4 調律")},
	    {"TM5 WIDTH", juce::String::fromUTF8("TM5 幅")}, {"TM6 CV OUT", juce::String::fromUTF8("TM6 CV出力")},
	    {"VR3 CUT OFF", juce::String::fromUTF8("VR3 カットオフ")}, {"LFO2 RATE", juce::String::fromUTF8("LFO2速度")},
	    {"LFO2 DEPTH", juce::String::fromUTF8("LFO2深さ")},
	    {"OSC  OSCILLATOR PATH", juce::String::fromUTF8("発振  オシレーター経路")}, {"VCF  FILTER PATH", juce::String::fromUTF8("VCF  フィルター経路")},
	    {"LFO  MODULATION", juce::String::fromUTF8("LFO  変調")}, {"ENV  AUX ENVELOPE", juce::String::fromUTF8("包絡  補助エンベロープ")},
	    {"AMP  AMPLIFIER PATH", juce::String::fromUTF8("増幅  アンプ経路")}, {"TRIM  HARDWARE CALIBRATION", juce::String::fromUTF8("調整  ハードウェア校正")},
	    {"LFO 2  MODULATION", juce::String::fromUTF8("LFO 2  変調")},
	    {"VCO", "VCO"},
	};
	auto it = t.find(en);
	return it != t.end() ? it->second : en;
}

// The system's Japanese font: Hiragino on macOS, Yu Gothic / Meiryo on Windows, Noto elsewhere.
inline juce::String fontName()
{
	static const juce::String name = [] {
		const auto names = juce::Font::findAllTypefaceNames();
		for (const char *n : {"Hiragino Sans", "Hiragino Kaku Gothic ProN", "Yu Gothic UI", "Yu Gothic", "Meiryo", "Noto Sans CJK JP", "Noto Sans JP"})
			if (names.contains(n))
				return juce::String(n);
		return juce::String("Hiragino Sans");
	}();
	return name;
}

inline juce::Font font(float height, bool bold = false)
{
	return juce::Font(juce::FontOptions(fontName(), height, bold ? juce::Font::bold : juce::Font::plain));
}

} // namespace jp
