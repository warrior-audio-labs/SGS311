#include "plugin.hpp"
#include "BandpassFilter.hpp"
#include <algorithm>
#include <cmath>
#include <functional>

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float sanitizef(float v) { return std::isfinite(v) ? v : 0.f; }
static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

struct SnapFilter {
	float centrePos = 0.f;
	float bwPos = 0.f;
	float amp = 1.f;
};
struct Snapshot311 {
	SnapFilter f[3];
	float morphTime = 1.f;
};

struct SGS311 : Module {
	enum ParamId {
		MORPH_AMT, MORPH_ATTEN, MORPHING_ON,
		F1_CENTRE, F1_CENTRE_ATTEN, F1_BW, F1_BW_ATTEN, F1_AMP, F1_AMP_ATTEN, F1_SOLO,
		F2_CENTRE, F2_CENTRE_ATTEN, F2_BW, F2_BW_ATTEN, F2_AMP, F2_AMP_ATTEN, F2_SOLO,
		F3_CENTRE, F3_CENTRE_ATTEN, F3_BW, F3_BW_ATTEN, F3_AMP, F3_AMP_ATTEN, F3_SOLO,
		SNAP_SEL, SNAP_MORPH_TIME,
		SNAP_F1_CENTRE, SNAP_F1_BW, SNAP_F1_AMP,
		SNAP_F2_CENTRE, SNAP_F2_BW, SNAP_F2_AMP,
		SNAP_F3_CENTRE, SNAP_F3_BW, SNAP_F3_AMP,
		PARAMS_LEN
	};
	enum InputId {
		MORPH_CV, MORPH_ADVANCE,
		F1_CENTRE_CV, F1_BW_CV, F1_AMP_CV, F1_AUDIO,
		F2_CENTRE_CV, F2_BW_CV, F2_AMP_CV, F2_AUDIO,
		F3_CENTRE_CV, F3_BW_CV, F3_AMP_CV, F3_AUDIO,
		ALL_IN,
		INPUTS_LEN
	};
	enum OutputId { F1_OUT, F2_OUT, F3_OUT, ALL_OUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	Snapshot311 snapshots[8];
	BandpassFilter filters[3];
	int lastSnapSel = -1;

	float morphPosEff = 0.f;
	int morphTargetIndex = 0;
	bool morphAnimActive = false;
	float morphAnimFrom = 0.f, morphAnimTo = 0.f, morphAnimElapsed = 0.f, morphAnimDur = 0.f;
	bool prevMorphingOn = false;
	bool prevAdvance = false;
	float prevMorphKnob = 0.f;

	float effCentreHz[3] = {250.f, 800.f, 2500.f};
	float effQVal[3] = {6.f, 6.f, 6.f};
	float capCentrePos[3] = {0.f, 0.f, 0.f};
	float capBwPos[3] = {0.f, 0.f, 0.f};
	float capAmp[3] = {1.f, 1.f, 1.f};

	int intParam(int id, int lo, int hi) {
		return clamp((int)std::round(sanitizef(params[id].getValue())), lo, hi);
	}
	float bipolarParam(int id) { return clampf(sanitizef(params[id].getValue()), -1.f, 1.f); }
	bool switchOn(int id) { return sanitizef(params[id].getValue()) > 0.5f; }

	static int centreParam(int f) { return F1_CENTRE + f * 7; }
	static int centreAttenParam(int f) { return F1_CENTRE_ATTEN + f * 7; }
	static int bwParam(int f) { return F1_BW + f * 7; }
	static int bwAttenParam(int f) { return F1_BW_ATTEN + f * 7; }
	static int ampParam(int f) { return F1_AMP + f * 7; }
	static int ampAttenParam(int f) { return F1_AMP_ATTEN + f * 7; }
	static int soloParam(int f) { return F1_SOLO + f * 7; }
	static int centreCvInput(int f) { return F1_CENTRE_CV + f * 4; }
	static int bwCvInput(int f) { return F1_BW_CV + f * 4; }
	static int ampCvInput(int f) { return F1_AMP_CV + f * 4; }
	static int audioInput(int f) { return F1_AUDIO + f * 4; }
	static int snapCentreParam(int f) { return SNAP_F1_CENTRE + f * 3; }
	static int snapBwParam(int f) { return SNAP_F1_BW + f * 3; }
	static int snapAmpParam(int f) { return SNAP_F1_AMP + f * 3; }

	void resetSnapshotsToDefaults() {
		const float centres[3] = {0.366f, 0.534f, 0.699f};
		for (int s = 0; s < 8; s++) {
			snapshots[s].morphTime = 1.f;
			for (int f = 0; f < 3; f++) {
				snapshots[s].f[f].centrePos = centres[f];
				snapshots[s].f[f].bwPos = 0.674f;
				snapshots[s].f[f].amp = 1.f;
			}
		}
	}

	struct CentreQuantity : ParamQuantity {
		float baseHz() {
			float v = clampf(sanitizef(getValue()), 0.f, 1.f);
			return 20.f * std::pow(1000.f, v);
		}
		float effHz() {
			auto* m = dynamic_cast<SGS311*>(module);
			if (!m)
				return baseHz();
			int f = (paramId >= F2_CENTRE && paramId < F3_CENTRE) ? 1 : (paramId >= F3_CENTRE ? 2 : 0);
			int cvId = centreCvInput(f);
			return m->inputs[cvId].isConnected() ? m->effCentreHz[f] : baseHz();
		}
		std::string getDisplayValueString() override { return string::f("%.3g Hz", (double)effHz()); }
		float getDisplayValue() override { return effHz(); }
		void setDisplayValue(float hz) override {
			float h = clampf(sanitizef(hz), 20.f, 20000.f);
			setValue(clampf(std::log(h / 20.f) / std::log(1000.f), 0.f, 1.f));
		}
	};

	struct BandwidthQuantity : ParamQuantity {
		float baseQ() {
			float v = clampf(sanitizef(getValue()), 0.f, 1.f);
			return 0.5f * std::pow(40.f, v);
		}
		float effQ() {
			auto* m = dynamic_cast<SGS311*>(module);
			if (!m)
				return baseQ();
			int f = (paramId >= F2_BW && paramId < F3_BW) ? 1 : (paramId >= F3_BW ? 2 : 0);
			int cvId = bwCvInput(f);
			return m->inputs[cvId].isConnected() ? m->effQVal[f] : baseQ();
		}
		std::string getDisplayValueString() override { return string::f("Q %.3g", (double)effQ()); }
		float getDisplayValue() override { return effQ(); }
		void setDisplayValue(float q) override {
			float qq = clampf(sanitizef(q), 0.5f, 20.f);
			setValue(clampf(std::log(qq / 0.5f) / std::log(40.f), 0.f, 1.f));
		}
	};

	struct SnapCentreQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float v = clamp01(sanitizef(getValue()));
			return string::f("%.3g Hz", (double)(20.f * std::pow(1000.f, v)));
		}
		float getDisplayValue() override { return 20.f * std::pow(1000.f, clamp01(sanitizef(getValue()))); }
		void setDisplayValue(float hz) override {
			float h = clampf(sanitizef(hz), 20.f, 20000.f);
			setValue(clampf(std::log(h / 20.f) / std::log(1000.f), 0.f, 1.f));
		}
	};

	struct SnapBandwidthQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float v = clamp01(sanitizef(getValue()));
			return string::f("Q %.3g", (double)(0.5f * std::pow(40.f, v)));
		}
		float getDisplayValue() override { return 0.5f * std::pow(40.f, clamp01(sanitizef(getValue()))); }
		void setDisplayValue(float q) override {
			float qq = clampf(sanitizef(q), 0.5f, 20.f);
			setValue(clampf(std::log(qq / 0.5f) / std::log(40.f), 0.f, 1.f));
		}
	};

	struct MorphQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<SGS311*>(module);
			float p = m ? m->morphPosEff : clamp01(sanitizef(getValue()));
			return string::f("Snapshot %.1f of 8", (double)(p * 7.f + 1.f));
		}
		float getDisplayValue() override {
			auto* m = dynamic_cast<SGS311*>(module);
			return m ? m->morphPosEff : clamp01(sanitizef(getValue()));
		}
		void setDisplayValue(float v) override { setValue(clamp01(sanitizef(v))); }
	};

	int snapshotSel() { return intParam(SNAP_SEL, 0, 7); }

	void syncSnapshotEditor() {
		int s = snapshotSel();
		params[SNAP_MORPH_TIME].setValue(snapshots[s].morphTime);
		for (int f = 0; f < 3; f++) {
			params[snapCentreParam(f)].setValue(snapshots[s].f[f].centrePos);
			params[snapBwParam(f)].setValue(snapshots[s].f[f].bwPos);
			params[snapAmpParam(f)].setValue(snapshots[s].f[f].amp);
		}
		lastSnapSel = s;
	}
	void applySnapshotEditor() {
		int s = snapshotSel();
		snapshots[s].morphTime = clampf(sanitizef(params[SNAP_MORPH_TIME].getValue()), 0.f, 10.f);
		for (int f = 0; f < 3; f++) {
			snapshots[s].f[f].centrePos = clamp01(sanitizef(params[snapCentreParam(f)].getValue()));
			snapshots[s].f[f].bwPos = clamp01(sanitizef(params[snapBwParam(f)].getValue()));
			snapshots[s].f[f].amp = clamp01(sanitizef(params[snapAmpParam(f)].getValue()));
		}
	}

	SGS311() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		resetSnapshotsToDefaults();

		configParam<MorphQuantity>(MORPH_AMT, 0.f, 1.f, 0.f, "Morph amount");
		configParam(MORPH_ATTEN, -1.f, 1.f, 1.f, "Morph CV attenuverter", "%", -100.f, 100.f);
		configSwitch(MORPHING_ON, 0.f, 1.f, 0.f, "Morphing on", {"Off", "On"});
		paramQuantities[MORPHING_ON]->randomizeEnabled = false;

		const float centreDefaults[3] = {0.366f, 0.534f, 0.699f};
		const char* fLetters[3] = {"1", "2", "3"};
		for (int f = 0; f < 3; f++) {
			std::string p = string::f("Filter %s", fLetters[f]);
			configParam<CentreQuantity>(centreParam(f), 0.f, 1.f, centreDefaults[f], p + " centre frequency");
			configParam(centreAttenParam(f), -1.f, 1.f, 1.f, p + " centre CV attenuverter", "%", -100.f, 100.f);
			configParam<BandwidthQuantity>(bwParam(f), 0.f, 1.f, 0.674f, p + " bandwidth");
			configParam(bwAttenParam(f), -1.f, 1.f, 1.f, p + " bandwidth CV attenuverter", "%", -100.f, 100.f);
			configParam(ampParam(f), 0.f, 1.f, 1.f, p + " amplitude", "%", 0.f, 100.f);
			configParam(ampAttenParam(f), -1.f, 1.f, 1.f, p + " amplitude CV attenuverter", "%", -100.f, 100.f);
			configSwitch(soloParam(f), 0.f, 1.f, 0.f, p + " solo", {"Off", "On"});
			paramQuantities[soloParam(f)]->randomizeEnabled = false;

			configInput(centreCvInput(f), p + " centre CV input");
			configInput(bwCvInput(f), p + " bandwidth CV input");
			configInput(ampCvInput(f), p + " amplitude CV input");
			configInput(audioInput(f), p + " audio input");
			configOutput(f, p + " audio output");
		}

		configParam(SNAP_SEL, 0.f, 7.f, 0.f, "Snapshot selector");
		if (auto* pq = getParamQuantity(SNAP_SEL)) { pq->snapEnabled = true; pq->displayOffset = 1.f; }
		configParam(SNAP_MORPH_TIME, 0.f, 10.f, 1.f, "Snapshot morph time", " s");
		for (int f = 0; f < 3; f++) {
			std::string p = string::f("Snapshot filter %s", fLetters[f]);
			configParam<SnapCentreQuantity>(snapCentreParam(f), 0.f, 1.f, centreDefaults[f], p + " centre");
			configParam<SnapBandwidthQuantity>(snapBwParam(f), 0.f, 1.f, 0.674f, p + " bandwidth");
			configParam(snapAmpParam(f), 0.f, 1.f, 1.f, p + " amplitude", "%", 0.f, 100.f);
		}
		paramQuantities[SNAP_SEL]->randomizeEnabled = false;
		paramQuantities[SNAP_MORPH_TIME]->randomizeEnabled = false;
		for (int f = 0; f < 3; f++) {
			paramQuantities[snapCentreParam(f)]->randomizeEnabled = false;
			paramQuantities[snapBwParam(f)]->randomizeEnabled = false;
			paramQuantities[snapAmpParam(f)]->randomizeEnabled = false;
		}

		configInput(MORPH_CV, "Morph CV input");
		configInput(MORPH_ADVANCE, "Morph advance pulse input");
		configInput(ALL_IN, "All input");
		configOutput(ALL_OUT, "All output");
		syncSnapshotEditor();
	}

	void onReset(const Module::ResetEvent& e) override {
		Module::onReset(e);
		resetSnapshotsToDefaults();
		for (auto& flt : filters)
			flt.reset();
		morphTargetIndex = 0;
		morphAnimActive = false;
		morphPosEff = 0.f;
		prevMorphingOn = false;
		prevAdvance = false;
		prevMorphKnob = 0.f;
		lastSnapSel = -1;
		syncSnapshotEditor();
	}

	void process(const ProcessArgs& args) override {
		float dt = sanitizef(args.sampleTime);
		if (dt < 0.f)
			dt = 0.f;
		float sr = (dt > 0.f) ? 1.f / dt : 48000.f;

		if (snapshotSel() != lastSnapSel)
			syncSnapshotEditor();
		else
			applySnapshotEditor();

		bool morphingOn = switchOn(MORPHING_ON);
		float morphKnob = clamp01(sanitizef(params[MORPH_AMT].getValue()));
		if (morphAnimActive && morphKnob != prevMorphKnob)
			morphAnimActive = false;
		prevMorphKnob = morphKnob;

		bool advGate = sanitizef(inputs[MORPH_ADVANCE].getVoltage()) >= 1.f;
		bool advEdge = advGate && !prevAdvance;
		prevAdvance = advGate;

		if (!prevMorphingOn && morphingOn)
			morphTargetIndex = clamp((int)std::round(morphPosEff * 7.f), 0, 7);
		if (!morphingOn && prevMorphingOn)
			morphAnimActive = false;
		prevMorphingOn = morphingOn;

		if (morphingOn && advEdge) {
			morphTargetIndex = (morphTargetIndex + 1) % 8;
			morphAnimFrom = morphPosEff;
			morphAnimTo = (float)morphTargetIndex / 7.f;
			morphAnimElapsed = 0.f;
			morphAnimDur = snapshots[morphTargetIndex].morphTime;
			morphAnimActive = true;
			if (morphAnimDur <= 0.001f) {
				morphPosEff = morphAnimTo;
				morphAnimActive = false;
			}
		}

		float pos;
		if (morphingOn && morphAnimActive) {
			morphAnimElapsed += dt;
			float frac = (morphAnimDur > 0.f) ? clamp01(morphAnimElapsed / morphAnimDur) : 1.f;
			pos = morphAnimFrom + (morphAnimTo - morphAnimFrom) * frac;
			if (frac >= 1.f)
				morphAnimActive = false;
		} else {
			pos = morphKnob;
			if (inputs[MORPH_CV].isConnected())
				pos = clamp01(pos + bipolarParam(MORPH_ATTEN) * clampf(sanitizef(inputs[MORPH_CV].getVoltage()), -10.f, 10.f) / 10.f);
		}
		morphPosEff = clamp01(pos);

		float allIn = inputs[ALL_IN].isConnected() ? clampf(sanitizef(inputs[ALL_IN].getVoltage()), -10.f, 10.f) : 0.f;
		bool anySolo = switchOn(soloParam(0)) || switchOn(soloParam(1)) || switchOn(soloParam(2));
		float allSum = 0.f;
		for (int f = 0; f < 3; f++) {
			float centrePos, bwPos, amp;
			if (morphingOn) {
				float cArr[8], bArr[8], aArr[8];
				for (int s = 0; s < 8; s++) {
					cArr[s] = snapshots[s].f[f].centrePos;
					bArr[s] = snapshots[s].f[f].bwPos;
					aArr[s] = snapshots[s].f[f].amp;
				}
				centrePos = morphLerpPos(cArr, 8, morphPosEff);
				bwPos = morphLerpPos(bArr, 8, morphPosEff);
				amp = morphLerpPos(aArr, 8, morphPosEff);
				capCentrePos[f] = centrePos;
				capBwPos[f] = bwPos;
				capAmp[f] = amp;
			} else {
				centrePos = clamp01(sanitizef(params[centreParam(f)].getValue()));
				bwPos = clamp01(sanitizef(params[bwParam(f)].getValue()));
				amp = clamp01(sanitizef(params[ampParam(f)].getValue()));
				capCentrePos[f] = centrePos;
				capBwPos[f] = bwPos;
				capAmp[f] = amp;
				if (inputs[centreCvInput(f)].isConnected())
					centrePos = clamp01(centrePos + bipolarParam(centreAttenParam(f)) * clampf(sanitizef(inputs[centreCvInput(f)].getVoltage()), -10.f, 10.f) / 10.f);
				if (inputs[bwCvInput(f)].isConnected())
					bwPos = clamp01(bwPos + bipolarParam(bwAttenParam(f)) * clampf(sanitizef(inputs[bwCvInput(f)].getVoltage()), -10.f, 10.f) / 10.f);
				if (inputs[ampCvInput(f)].isConnected())
					amp = clamp01(amp + bipolarParam(ampAttenParam(f)) * clampf(sanitizef(inputs[ampCvInput(f)].getVoltage()), -10.f, 10.f) / 10.f);
			}
			effCentreHz[f] = 20.f * std::pow(1000.f, centrePos);
			effQVal[f] = 0.5f * std::pow(40.f, bwPos);

			float in = inputs[audioInput(f)].isConnected() ? clampf(sanitizef(inputs[audioInput(f)].getVoltage()), -10.f, 10.f) : allIn;
			float y = filters[f].process(in, effCentreHz[f], effQVal[f], sr) * amp;
			y = clampf(y, -10.f, 10.f);
			outputs[f].setVoltage(y);
			if (!anySolo || switchOn(soloParam(f)))
				allSum += y;
		}
		outputs[ALL_OUT].setVoltage(clampf(allSum, -10.f, 10.f));
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_t* snapsJ = json_array();
		for (int s = 0; s < 8; s++) {
			json_t* sj = json_object();
			json_object_set_new(sj, "time", json_real(snapshots[s].morphTime));
			json_t* fj = json_array();
			for (int f = 0; f < 3; f++) {
				json_t* o = json_object();
				json_object_set_new(o, "centrePos", json_real(snapshots[s].f[f].centrePos));
				json_object_set_new(o, "bwPos", json_real(snapshots[s].f[f].bwPos));
				json_object_set_new(o, "amp", json_real(snapshots[s].f[f].amp));
				json_array_append_new(fj, o);
			}
			json_object_set_new(sj, "filters", fj);
			json_array_append_new(snapsJ, sj);
		}
		json_object_set_new(rootJ, "snapshots", snapsJ);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		if (!rootJ)
			return;
		json_t* snapsJ = json_object_get(rootJ, "snapshots");
		if (snapsJ && json_is_array(snapsJ)) {
			size_t n = std::min((size_t)8, json_array_size(snapsJ));
			for (size_t si = 0; si < n; si++) {
				json_t* sj = json_array_get(snapsJ, si);
				if (!sj || !json_is_object(sj))
					continue;
				json_t* v = json_object_get(sj, "time");
				if (v && (json_is_real(v) || json_is_integer(v)))
					snapshots[si].morphTime = clampf((float)json_number_value(v), 0.f, 10.f);
				json_t* fj = json_object_get(sj, "filters");
				if (fj && json_is_array(fj)) {
					size_t nf = std::min((size_t)3, json_array_size(fj));
					for (size_t fi = 0; fi < nf; fi++) {
						json_t* o = json_array_get(fj, fi);
						if (!o || !json_is_object(o))
							continue;
						SnapFilter& sf = snapshots[si].f[fi];
						v = json_object_get(o, "centrePos"); if (v && (json_is_real(v) || json_is_integer(v))) sf.centrePos = clamp01((float)json_number_value(v));
						v = json_object_get(o, "bwPos"); if (v && (json_is_real(v) || json_is_integer(v))) sf.bwPos = clamp01((float)json_number_value(v));
						v = json_object_get(o, "amp"); if (v && (json_is_real(v) || json_is_integer(v))) sf.amp = clamp01((float)json_number_value(v));
					}
				}
			}
		}
		lastSnapSel = -1;
		syncSnapshotEditor();
	}
};

struct SGS311Widget : ModuleWidget {
	SGS311Widget(SGS311* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/SGS311.svg")));

		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Globals (locked tab order).
		addParam(createParamCentered<RoundBlackKnob>(Vec(60.f, 54.f), module, SGS311::MORPH_AMT));
		addInput(createInputCentered<PJ301MPort>(Vec(140.f, 54.f), module, SGS311::MORPH_CV));
		addParam(createParamCentered<RoundBlackKnob>(Vec(220.f, 54.f), module, SGS311::MORPH_ATTEN));
		addInput(createInputCentered<PJ301MPort>(Vec(300.f, 54.f), module, SGS311::MORPH_ADVANCE));
		addParam(createParamCentered<CKSS>(Vec(380.f, 54.f), module, SGS311::MORPHING_ON));

		const float filtY[3] = {126.f, 198.f, 270.f};
		for (int f = 0; f < 3; f++) {
			float y = filtY[f];
			auto BX = [](int i) { return 20.f + (float)i * 32.f; };
			addParam(createParamCentered<RoundBlackKnob>(Vec(BX(0), y), module, SGS311::centreParam(f)));
			addInput(createInputCentered<PJ301MPort>(Vec(BX(1), y), module, SGS311::centreCvInput(f)));
			addParam(createParamCentered<RoundBlackKnob>(Vec(BX(2), y), module, SGS311::centreAttenParam(f)));
			addParam(createParamCentered<RoundBlackKnob>(Vec(BX(3), y), module, SGS311::bwParam(f)));
			addInput(createInputCentered<PJ301MPort>(Vec(BX(4), y), module, SGS311::bwCvInput(f)));
			addParam(createParamCentered<RoundBlackKnob>(Vec(BX(5), y), module, SGS311::bwAttenParam(f)));
			addParam(createParamCentered<RoundBlackKnob>(Vec(BX(6), y), module, SGS311::ampParam(f)));
			addInput(createInputCentered<PJ301MPort>(Vec(BX(7), y), module, SGS311::ampCvInput(f)));
			addParam(createParamCentered<RoundBlackKnob>(Vec(BX(8), y), module, SGS311::ampAttenParam(f)));
			addParam(createParamCentered<CKSS>(Vec(BX(9), y), module, SGS311::soloParam(f)));
			addInput(createInputCentered<PJ301MPort>(Vec(BX(10), y), module, SGS311::audioInput(f)));
			addOutput(createOutputCentered<PJ301MPort>(Vec(BX(11), y), module, f));
		}

		// Snapshot editor band + All ports (tab order last).
		auto SX = [](int i) { return 18.f + (float)i * 32.f; };
		float sy = 334.f;
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(SX(0), sy), module, SGS311::SNAP_SEL));
		addParam(createParamCentered<RoundBlackKnob>(Vec(SX(1), sy), module, SGS311::SNAP_MORPH_TIME));
		for (int f = 0; f < 3; f++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(SX(2 + f * 3), sy), module, SGS311::snapCentreParam(f)));
			addParam(createParamCentered<RoundBlackKnob>(Vec(SX(3 + f * 3), sy), module, SGS311::snapBwParam(f)));
			addParam(createParamCentered<RoundBlackKnob>(Vec(SX(4 + f * 3), sy), module, SGS311::snapAmpParam(f)));
		}
		addInput(createInputCentered<PJ301MPort>(Vec(SX(11), sy), module, SGS311::ALL_IN));
		addOutput(createOutputCentered<PJ301MPort>(Vec(SX(12), sy), module, SGS311::ALL_OUT));
	}

	void withSnapHistory(SGS311* module, const std::string& name, std::function<void()> fn) {
		json_t* oldJ = module->toJson();
		fn();
		history::ModuleChange* h = new history::ModuleChange;
		h->name = name;
		h->moduleId = module->id;
		h->oldModuleJ = oldJ;
		h->newModuleJ = module->toJson();
		APP->history->push(h);
	}

	void appendContextMenu(Menu* menu) override {
		SGS311* m = dynamic_cast<SGS311*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Capture current settings to snapshot", "", [=]() {
			withSnapHistory(m, "capture current settings to snapshot", [=]() {
				int s = m->snapshotSel();
				for (int f = 0; f < 3; f++) {
					m->snapshots[s].f[f].centrePos = m->capCentrePos[f];
					m->snapshots[s].f[f].bwPos = m->capBwPos[f];
					m->snapshots[s].f[f].amp = m->capAmp[f];
				}
				m->syncSnapshotEditor();
			});
		}));
		menu->addChild(createMenuItem("Clear snapshot", "", [=]() {
			withSnapHistory(m, "clear snapshot", [=]() {
				Snapshot311 def;
				const float centres[3] = {0.366f, 0.534f, 0.699f};
				def.morphTime = 1.f;
				for (int f = 0; f < 3; f++) {
					def.f[f].centrePos = centres[f];
					def.f[f].bwPos = 0.674f;
					def.f[f].amp = 1.f;
				}
				m->snapshots[m->snapshotSel()] = def;
				m->syncSnapshotEditor();
			});
		}));
	}
};

Model* modelSGS311 = createModel<SGS311, SGS311Widget>("SGS311");
