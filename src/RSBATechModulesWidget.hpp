#pragma once
#include "plugin.hpp"
#include "mapping/MappingModule.hpp"

namespace RSBATechModules {

/**
 * A slot's RackParam, found again by its module's id each time it is used. A menu item can outlive the module
 * whose slot it shows (it can sit in another module's parameter menu): it then gets nullptr and does nothing
 * (M5).
 */
struct SlotParam {
	int64_t moduleId = -1;
	int id = 0;
	SlotParam() {}
	SlotParam(MappingModule* module, int id) : moduleId(module->id), id(id) {}
	RackParam* get() const {
		MappingModule* m = dynamic_cast<MappingModule*>(APP->engine->getModule(moduleId));
		return m ? &m->rackParam[id] : nullptr;
	}
};

struct SlewSlider : ui::Slider {
	struct SlewQuantity : Quantity {
		const float SLEW_MIN = 0.f;
		const float SLEW_MAX = 5.f;
		SlotParam p;
		void setValue(float value) override {
			value = clamp(value, SLEW_MIN, SLEW_MAX);
			if (RackParam* rp = p.get()) rp->setSlew(value);
		}
		float getValue() override {
			RackParam* rp = p.get();
			return rp ? rp->getSlew() : 0.f;
		}
		float getDefaultValue() override {
			return 0.f;
		}
		std::string getLabel() override {
			return "Slew-limiting";
		}
		int getDisplayPrecision() override {
			return 2;
		}
		float getMaxValue() override {
			return SLEW_MAX;
		}
		float getMinValue() override {
			return SLEW_MIN;
		}
	}; // struct SlewQuantity

	SlewSlider(MappingModule* module, int id) {
		box.size.x = 220.0f;
		quantity = construct<SlewQuantity>(&SlewQuantity::p, SlotParam(module, id));
	}
	~SlewSlider() {
		delete quantity;
	}
}; // struct SlewSlider

struct ScalingInputLabel : MenuLabelEx {
	SlotParam p;
	void step() override {
		RackParam* p = this->p.get();
		if (!p) return;
		float min = std::min(p->getMin(), p->getMax());
		float max = std::max(p->getMin(), p->getMax());

		float g1 = rescale(0.f, min, max, p->limitMin, p->limitMax);
		g1 = clamp(g1, p->limitMin, p->limitMax);
		int g1a = std::round(g1);
		float g2 = rescale(1.f, min, max, p->limitMin, p->limitMax);
		g2 = clamp(g2, p->limitMin, p->limitMax);
		int g2a = std::round(g2);

		rightText = string::f("[%i, %i]", g1a, g2a);
	}
}; // struct ScalingInputLabel

struct ScalingOutputLabel : MenuLabelEx {
	SlotParam p;
	void step() override {
		RackParam* p = this->p.get();
		if (!p) return;
		float min = p->getMin();
		float max = p->getMax();

		float f1 = rescale(p->limitMin, p->limitMin, p->limitMax, min, max);
		f1 = clamp(f1, 0.f, 1.f) * 100.f;
		float f2 = rescale(p->limitMax, p->limitMin, p->limitMax, min, max);
		f2 = clamp(f2, 0.f, 1.f) * 100.f;

		rightText = string::f("[%.1f%%, %.1f%%]", f1, f2);
	}
}; // struct ScalingOutputLabel

struct MinSlider : SubMenuSlider {
	struct MinQuantity : Quantity {
		SlotParam p;
		void setValue(float value) override {
			value = clamp(value, -1.f, 2.f);
			if (RackParam* rp = p.get()) rp->setMin(value);
		}
		float getValue() override {
			RackParam* rp = p.get();
			return rp ? rp->getMin() : 0.f;
		}
		float getDefaultValue() override {
			return 0.f;
		}
		float getMinValue() override {
			return -1.f;
		}
		float getMaxValue() override {
			return 2.f;
		}
		float getDisplayValue() override {
			return getValue() * 100;
		}
		void setDisplayValue(float displayValue) override {
			setValue(displayValue / 100);
		}
		std::string getLabel() override {
			return "Low";
		}
		std::string getUnit() override {
			return "%";
		}
		int getDisplayPrecision() override {
			return 3;
		}
	}; // struct MinQuantity

	MinSlider(MappingModule* module, int id) {
		box.size.x = 220.0f;
		quantity = construct<MinQuantity>(&MinQuantity::p, SlotParam(module, id));
	}
	~MinSlider() {
		delete quantity;
	}
}; // struct MinSlider

struct MaxSlider : SubMenuSlider {
	struct MaxQuantity : Quantity {
		SlotParam p;
		void setValue(float value) override {
			value = clamp(value, -1.f, 2.f);
			if (RackParam* rp = p.get()) rp->setMax(value);
		}
		float getValue() override {
			RackParam* rp = p.get();
			return rp ? rp->getMax() : 1.f;
		}
		float getDefaultValue() override {
			return 1.f;
		}
		float getMinValue() override {
			return -1.f;
		}
		float getMaxValue() override {
			return 2.f;
		}
		float getDisplayValue() override {
			return getValue() * 100;
		}
		void setDisplayValue(float displayValue) override {
			setValue(displayValue / 100);
		}
		std::string getLabel() override {
			return "High";
		}
		std::string getUnit() override {
			return "%";
		}
		int getDisplayPrecision() override {
			return 3;
		}
	}; // struct MaxQuantity

	MaxSlider(MappingModule* module, int id) {
		box.size.x = 220.0f;
		quantity = construct<MaxQuantity>(&MaxQuantity::p, SlotParam(module, id));
	}
	~MaxSlider() {
		delete quantity;
	}
}; // struct MaxSlider


}  // namespace Orestes