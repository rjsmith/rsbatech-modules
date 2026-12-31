#pragma once
#include "../RSBATechModules.hpp"

namespace RSBATechModules {

/**
 * What a module sends to its controller. Orestes-One's E1Link (MIDI and SysEx to the Electra One) and
 * Pylades' OscLink (OSC to TouchOSC) implement it.
 */
struct ControllerLink {
	virtual ~ControllerLink() {}
	/** Sends a value to an NRPN control. False if not sent: unchanged, the controller's own value, or the link is off. */
	virtual bool sendValue(int nprn, int value, int lastReceived, bool force) = 0;
	/** Ends the values of one processing step. A link that holds values back sends them here; moduleChanging is
	 *  true while a module change is being sent. */
	virtual void flushValues(bool moduleChanging) {}
	/** Sends a control's label and display value. */
	virtual void sendControlUpdate(int nprn, const std::string& name, const std::string& displayValue) = 0;
	/** Tells the controller that a module change starts. Called from the UI thread. */
	virtual void beginModuleChange(const std::string& key, const std::string& displayName, math::Vec pos,
	                               int maxNprn, const std::array<std::string, MAX_PAGES>& pageLabels) = 0;
	/** Sends one page's new name (page counts from 0); an empty name means the controller's default. Called from the UI thread. */
	virtual void sendPageLabel(int page, const std::string& label) = 0;
	/** Tells the controller that a module change, and the values sent for it, are complete. */
	virtual void endModuleChange() = 0;
	/** Called from the UI thread. */
	virtual void sendModuleList(const std::vector<RackMappedModuleListItem>& modules) = 0;
	virtual void sendVersion(const std::string& version) = 0;
	/** Forgets the values sent, so the next value to each control is sent even if it is unchanged. */
	virtual void forgetSentValues() = 0;
};

/**
 * One mapping's NRPN control: the controller's latest value for it, and sending a value to it.
 */
struct NprnAdapter {
	ControllerLink* link = nullptr;
	/** The module's last value received per NRPN (-1 if none), when it arrived, and the module's clock */
	int* valuesNprn = nullptr;
	const uint32_t* valuesNprnTs = nullptr;
	const uint32_t* ts = nullptr;
	RackParam* param = nullptr;

	int current = -1;
	uint32_t lastTs = 0;

	/** [Stored to Json] */
	int nprn;
	/** [Stored to Json] */
	NPRNMODE nprnMode;

	void attach(ControllerLink* link, int* valuesNprn, const uint32_t* valuesNprnTs, const uint32_t* ts, RackParam* param) {
		this->link = link;
		this->valuesNprn = valuesNprn;
		this->valuesNprnTs = valuesNprnTs;
		this->ts = ts;
		this->param = param;
	}

	bool process() {
		int previous = current;

		// If the controller has sent a new value since the one stored in this adapter, take it
		if (valuesNprnTs[nprn] > lastTs) {
			current = valuesNprn[nprn];
			lastTs = *ts;
		}

		return current >= 0 && current != previous;
	}

	int getValue() {
		return current;
	}

	void setValue(int value, bool sendOnly) {
		if (nprn == -1) return;
		if (link->sendValue(nprn, value, valuesNprn[nprn], current == -1)) {
			// Assume the controller sets its control to the value just sent, without waiting to find out if it did
			valuesNprn[nprn] = -1;
		}
		if (!sendOnly) current = value;
	}

	void reset() {
		nprn = -1;
		current = -1;
	}

	void resetValue() {
		current = -1;
	}

	int getNprn() {
		return nprn;
	}

	void setNprn(int nprn) {
		this->nprn = nprn;
		current = -1;
	}

	bool get14bit() {
		return true;
	}

	void set14bit(bool value) {
		param->setLimits(0, CONTROLLER_VALUE_MAX, -1);
	}
};

} // namespace RSBATechModules
