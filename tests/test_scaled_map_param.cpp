// ScaledMapParam (src/digital/ScaledMapParam.hpp) and RackParam (src/RSBATechModules.hpp):
// the conversion between 14-bit controller values and a Rack parameter.
#include "test.hpp"
#include "RSBATechModules.hpp"

#include <cstring>
#include <new>

using namespace RSBATechModules;

namespace {

// Orestes-One configures its 14-bit NRPN params like this.
const int MAX14 = 16383;

struct OneParamModule : Module {
	OneParamModule(float min = 0.f, float max = 10.f, float def = 5.f) {
		config(1, 0, 0, 0);
		configParam(0, min, max, def, "P");
	}
	float value() { return params[0].getValue(); }
};

// Set up and bind a param the way OrestesOneModule / PyladesModule do: setLimits() in the
// constructor, reset() from onReset(), then each process() cycle assigns paramQuantity directly
// and reads getValue() for feedback, which primes the param's view of the current value.
// (The modules never call setParamQuantity().)
template <typename P>
void bind(P& p, OneParamModule& m) {
	p.setLimits(0, MAX14, -1);
	p.reset();
	p.paramQuantity = m.paramQuantities[0];
	p.getValue();
}

} // namespace

// --- ScaledMapParam: controller -> parameter ---

TEST("ScaledMapParam: full-scale controller values reach the param's min and max") {
	OneParamModule m;
	ScaledMapParam<int> p;
	bind(p, m);

	p.setValue(MAX14);
	p.process();
	CHECK_NEAR(m.value(), 10.f, 1e-4);

	p.setValue(0);
	p.process();
	CHECK_NEAR(m.value(), 0.f, 1e-4);
}

TEST("ScaledMapParam: mid-scale value maps linearly onto the param range") {
	OneParamModule m(-5.f, 5.f, 0.f);
	ScaledMapParam<int> p;
	bind(p, m);

	p.setValue(MAX14 / 4);
	p.process();
	CHECK_NEAR(m.value(), -5.f + 10.f * (MAX14 / 4) / float(MAX14), 1e-4);
}

TEST("ScaledMapParam: out-of-range controller values are clamped") {
	OneParamModule m;
	ScaledMapParam<int> p;
	bind(p, m);

	p.setValue(MAX14 * 2);
	p.process();
	CHECK_NEAR(m.value(), 10.f, 1e-4);

	p.setValue(-100);
	p.process();
	CHECK_NEAR(m.value(), 0.f, 1e-4);
}

TEST("ScaledMapParam: process() before any setValue() leaves the param untouched") {
	OneParamModule m(0.f, 10.f, 7.f);
	ScaledMapParam<int> p;
	bind(p, m);

	p.process();
	CHECK_NEAR(m.value(), 7.f, 1e-6);
}

TEST("ScaledMapParam: process() without a bound param does nothing") {
	ScaledMapParam<int> p;
	p.setLimits(0, MAX14, -1);
	p.reset();
	p.setValue(100);
	p.process(); // must not dereference the null paramQuantity
	CHECK(p.paramQuantity == nullptr);
	CHECK_EQ(p.getLightBrightness(), 0.f);
}

TEST("ScaledMapParam: min/max narrow the param range the controller covers") {
	OneParamModule m;
	ScaledMapParam<int> p;
	bind(p, m);
	p.setMin(0.2f);
	p.setMax(0.8f);

	p.setValue(0);
	p.process();
	CHECK_NEAR(m.value(), 2.f, 1e-4);

	p.setValue(MAX14);
	p.process();
	CHECK_NEAR(m.value(), 8.f, 1e-4);
}

TEST("ScaledMapParam: min > max inverts the control") {
	OneParamModule m;
	ScaledMapParam<int> p;
	bind(p, m);
	p.setMin(1.f);
	p.setMax(0.f);

	p.setValue(0);
	p.process();
	CHECK_NEAR(m.value(), 10.f, 1e-4);
}

TEST("ScaledMapParam: changing min re-applies the last controller value") {
	OneParamModule m;
	ScaledMapParam<int> p;
	bind(p, m);

	p.setValue(0);
	p.process();
	CHECK_NEAR(m.value(), 0.f, 1e-4);

	p.setMin(0.5f);
	p.process();
	CHECK_NEAR(m.value(), 5.f, 1e-4);
}

TEST("ScaledMapParam: snapped params are rounded to whole values") {
	OneParamModule m(0.f, 4.f, 0.f);
	m.paramQuantities[0]->snapEnabled = true;
	ScaledMapParam<int> p;
	bind(p, m);

	p.setValue(int(MAX14 * 0.6f)); // 2.4 before snapping
	p.process();
	CHECK_EQ(m.value(), 2.f);
}

TEST("ScaledMapParam: slew moves the param gradually towards the target") {
	OneParamModule m(0.f, 10.f, 0.f);
	ScaledMapParam<int> p;
	bind(p, m);
	p.setSlew(1.f);

	p.setValue(MAX14);
	p.process(1.f / 48000.f);
	float first = m.value();
	CHECK(first > 0.f);
	CHECK(first < 10.f);

	for (int i = 0; i < 48000; i++) p.process(1.f / 48000.f);
	CHECK(m.value() > first);
}

TEST("ScaledMapParam: slew is ignored when no sample time is given") {
	OneParamModule m(0.f, 10.f, 0.f);
	ScaledMapParam<int> p;
	bind(p, m);
	p.setSlew(1.f);

	p.setValue(MAX14);
	p.process();
	CHECK_NEAR(m.value(), 10.f, 1e-4);
}

// --- ScaledMapParam: parameter -> controller (feedback) ---

TEST("ScaledMapParam: getValue() echoes the last controller value while the param is unchanged") {
	OneParamModule m;
	ScaledMapParam<int> p;
	bind(p, m);

	p.setValue(1234);
	p.process();
	CHECK_EQ(p.getValue(), 1234); // exact, not a lossy round trip through the float param
}

TEST("ScaledMapParam: getValue() follows a param moved by something else") {
	OneParamModule m;
	ScaledMapParam<int> p;
	bind(p, m);

	m.paramQuantities[0]->setValue(2.5f);
	CHECK_EQ(p.getValue(), int(0.25f * MAX14));
}

TEST("ScaledMapParam: getValue() maps back through min/max") {
	OneParamModule m;
	ScaledMapParam<int> p;
	bind(p, m);
	p.setMin(0.5f);
	p.setMax(1.f);

	m.paramQuantities[0]->setValue(7.5f); // halfway through the 0.5..1 window
	CHECK_EQ(p.getValue(), int(0.5f * MAX14));

	m.paramQuantities[0]->setValue(1.f); // below the window: clamped to the bottom
	CHECK_EQ(p.getValue(), 0);
}

TEST("ScaledMapParam: getValue() on a snapped param reads the snapped value") {
	OneParamModule m(0.f, 4.f, 2.f);
	m.paramQuantities[0]->snapEnabled = true;
	ScaledMapParam<int> p;
	bind(p, m);

	m.paramQuantities[0]->setValue(3.f);
	CHECK_EQ(p.getValue(), int(0.75f * MAX14));
}

TEST("ScaledMapParam: reset(true) restores default settings, reset(false) keeps them") {
	ScaledMapParam<int> p;
	p.setLimits(0, MAX14, -1);
	p.setMin(0.1f);
	p.setMax(0.9f);
	p.setSlew(2.f);

	p.reset(false);
	CHECK_EQ(p.getMin(), 0.1f);
	CHECK_EQ(p.getMax(), 0.9f);
	CHECK_EQ(p.getSlew(), 2.f);
	CHECK(p.paramQuantity == nullptr);

	p.reset(true);
	CHECK_EQ(p.getMin(), 0.f);
	CHECK_EQ(p.getMax(), 1.f);
	CHECK_EQ(p.getSlew(), 0.f);
}

// --- RackParam: clocked (deferred) changes, pickup, reset to default ---

TEST("RackParam: with no clock mode, values apply immediately") {
	OneParamModule m;
	RackParam p;
	bind(p, m);

	p.setValue(MAX14);
	p.process();
	CHECK_NEAR(m.value(), 10.f, 1e-4);
}

TEST("RackParam: ARM defers a value until its clock source ticks") {
	OneParamModule m;
	RackParam p;
	bind(p, m);
	p.clockMode = RackParam::CLOCKMODE::ARM;
	p.clockSource = 2;

	p.setValue(MAX14);
	p.process();
	CHECK_NEAR(m.value(), 5.f, 1e-4);
	CHECK_EQ(p.getValue(), MAX14); // feedback shows the armed value

	p.tick(1); // a different clock
	p.process();
	CHECK_NEAR(m.value(), 5.f, 1e-4);

	p.tick(2);
	p.process();
	CHECK_NEAR(m.value(), 10.f, 1e-4);
}

TEST("RackParam: ARM_DEFERRED_FEEDBACK reports the param value from the last tick") {
	OneParamModule m;
	RackParam p;
	bind(p, m);
	p.clockMode = RackParam::CLOCKMODE::ARM_DEFERRED_FEEDBACK;
	p.clockSource = 0;

	p.setValue(0);
	p.tick(0);
	p.process();
	p.tick(1); // refresh the feedback value without applying anything new
	CHECK_EQ(p.getValue(), 0);

	m.paramQuantities[0]->setValue(10.f);
	CHECK_EQ(p.getValue(), 0); // not updated until the next tick
	p.tick(1);
	CHECK_EQ(p.getValue(), MAX14);
}

// Regression test. The bug it caught: resetToDefault (and setValueDeffered, getValueLast) have no initialiser,
// and the base constructor's reset() call cannot reach RackParam::reset(). Latent: both modules call reset()
// from onReset() before use.
TEST("RackParam: a newly constructed RackParam has no pending reset-to-default") {
	// Construct over non-zero memory so the uninitialised field is predictable.
	alignas(RackParam) unsigned char buf[sizeof(RackParam)];
	std::memset(buf, 0xFF, sizeof(buf));
	RackParam* p = new (buf) RackParam;
	CHECK(!p->resetToDefault);
	p->RackParam::~RackParam();
}

TEST("RackParam: reset(true) clears the clock settings, reset(false) keeps them") {
	RackParam p;
	p.clockMode = RackParam::CLOCKMODE::ARM;
	p.clockSource = 3;

	p.reset(false);
	CHECK(p.clockMode == RackParam::CLOCKMODE::ARM);
	CHECK_EQ(p.clockSource, 3);

	p.reset(true);
	CHECK(p.clockMode == RackParam::CLOCKMODE::OFF);
	CHECK_EQ(p.clockSource, 0);
}

TEST("RackParam: isNear() accepts values within 3% of the current value (pickup)") {
	OneParamModule m;
	RackParam p;
	bind(p, m);
	m.paramQuantities[0]->setValue(5.f);
	int current = p.getValue();
	int delta3 = (MAX14 + 1) * 3 / 100;

	CHECK(p.isNear(current));
	CHECK(p.isNear(current + delta3));
	CHECK(p.isNear(current - delta3));
	CHECK(!p.isNear(current + delta3 + 1));
	CHECK(!p.isNear(current - delta3 - 1));
	CHECK(!p.isNear(-1)); // "no value yet"
}

TEST("RackParam: isNear() with a jump also requires the jump to be within 7%") {
	OneParamModule m;
	RackParam p;
	bind(p, m);
	m.paramQuantities[0]->setValue(5.f);
	int current = p.getValue();
	int delta7 = (MAX14 + 1) * 7 / 100;

	CHECK(p.isNear(current, current + delta7));
	CHECK(!p.isNear(current, current + delta7 + 1));
}

TEST("RackParam: setValueToDefault() resets the param on the next process()") {
	OneParamModule m(0.f, 10.f, 3.f);
	RackParam p;
	bind(p, m);
	m.paramQuantities[0]->setValue(9.f);

	p.setValueToDefault();
	CHECK_NEAR(m.value(), 9.f, 1e-6); // nothing happens until process()
	p.process();
	CHECK_NEAR(m.value(), 3.f, 1e-6);
	CHECK(!p.resetToDefault);
}
