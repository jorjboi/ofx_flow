#pragma once
#include "ofMain.h"
#include "ofxFlowTools.h"

using namespace flowTools;

class ofApp : public ofBaseApp{
public:
	void setup();
	void update();
	void draw();
	void windowResized(ofResizeEventArgs & _resize){ windowWidth = _resize.width; windowHeight = _resize.height; }

	int densityWidth, densityHeight, simulationWidth, simulationHeight, windowWidth, windowHeight;
	int flowWidth, flowHeight;

	ftFluidFlow   fluidFlow;
	ofFbo         densityFbo;
	ofFloatPixels velocityPixels;
	ofTexture     velocityTex;

	void audioIn(ofSoundBuffer& input) override;
	void exit() override;

	ofSoundStream soundStream;
	float micRaw = 0.0f;
	float micAvg = 0.0f;
};