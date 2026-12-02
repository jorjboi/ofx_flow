#include "ofApp.h"

void ofApp::setup(){

	ofSetFrameRate(60);

	// create 3 different grid resolutions
	densityWidth = 1280; // full res
	densityHeight = 720;
	simulationWidth = densityWidth / 2; // half res for fluids physics on gpu
	simulationHeight = densityHeight / 2;
	flowWidth = 128; // cpu wind grid
	flowHeight = 72;
	windowWidth = ofGetWindowWidth();
	windowHeight = ofGetWindowHeight();

	// initialize our ftFluidFlow (core 2D fluid simulation class)
	fluidFlow.setup(simulationWidth, simulationHeight, densityWidth, densityHeight);

	// disable smoke buoyancy
	fluidFlow.setBuoyancySigma(0.0f);
	fluidFlow.setBuoyancyWeight(0.0f);

	// initialize frame buffer object w 16-bit float for higher precision
	densityFbo.allocate(densityWidth, densityHeight, GL_RGBA16F);
	ftUtil::zero(densityFbo);

	// initialize cpu pixel array (float) and gpu texture 
	velocityPixels.allocate(flowWidth, flowHeight, OF_PIXELS_RGBA);
	velocityTex.allocate(flowWidth, flowHeight, GL_RGBA32F);

	// initalize and open an io soundStream for mic input
	ofSoundStreamSettings settings;
	settings.setInListener(this);
	settings.sampleRate = 44100; // 44.1 kHz
	settings.numInputChannels = 1;
	settings.numOutputChannels = 0;
	settings.bufferSize = 256;
	soundStream.setup(settings);
}

//--------------------------------------------------------------
void ofApp::update(){

	// estimate current frame duration (1.0 / fps) and total elapsed time 
	float dt = 1.0f / 60.0;
	float t  = ofGetElapsedTimef();

	micAvg = ofLerp(micAvg, micRaw, 0.01f); // moves average closer to raw mic input by 1% per frame
	float ratio = micRaw / std::max(micAvg, 0.002f); // compare current loudness against room average 
	float audio = ofClamp((ratio - 1.15f) * 1.5, 0.0f, 1.0f); // ignore ambient noise changes below 1.15x, boosts, maps to 0.0 to 1.0

	// map audio into simulation
	float densityScale = 0.012f + audio * 0.020f; // update colors/streaks
	float noiseScale = 0.03f;
	float noiseSpeed = 0.06f;
	float forceScale = 0.65f + audio * 3.0f; // affects Wind X and Wind Y of the wind grid
	
	// for debugging
	// ofSetWindowTitle("raw:" + ofToString(micRaw, 4) + " avg:" + ofToString(micAvg, 4) + " audio:" + ofToString(audio, 2));

	// color pallete
	static const ofColor palette[7] = {
		ofColor(246, 229, 198),
		ofColor(218, 160, 88),
		ofColor(188, 92, 50),
		ofColor(145, 56, 38),
		ofColor(90, 155, 210),
		ofColor(54, 35, 28),
		ofColor(75, 130, 185),
	};

	// color emitter
	densityFbo.begin();
	ofPushStyle();
	ofClear(0, 0, 0, 0);
	ofEnableBlendMode(OF_BLENDMODE_DISABLED);

	// draw 30 horizontal bands
	const int count = 30;
	for (int i = 0; i < count; i++) {
		// sample noise and maps it to left/right edges of screen on a different path
		float x = ofMap(ofNoise(t * 0.05f + i * 13.7f), 0.2f, 0.8f, -100.0f, densityWidth + 100.0f);
		// spaces bands evenly from top to bottom and then add random offset
		float y = ((i + 0.5f) / count) * densityHeight + ofSignedNoise(t * 0.06f + i * 7.3f) * 45.0f;

		float w = 140.0f + ofNoise(t * 0.04f + i * 3.1f) * 180.0f;
		float h = 10.0f + ofNoise(t * 0.04f + i * 5.9f) * 28.0f;

		const ofColor& c = palette[i % 7];
		float streakScale = densityScale; // scaled by audio gain

		// choose only certain streaks (Every 7th) to brighten & narrow on loud peaks
		if (i % 7 == 0 && audio > 0.35f) {
			float peak = (audio - 0.35f) / 0.65f; // if audio gain passses 35%
			streakScale += peak * peak * 0.045f; // sharp highlight without flooding
			h *= 0.4f;                           // thin ribbon
		}
		ofSetColor(ofFloatColor((c.r / 255.0f) * streakScale,
		                        (c.g / 255.0f) * streakScale,
		                        (c.b / 255.0f) * streakScale,
		                        streakScale));
		ofDrawEllipse(x, y, w, h);
	}

	// end off-screen drawing
	ofPopStyle();
	densityFbo.end(); 

	// velocity field of 2D Perlin noise
	float* data = velocityPixels.getData(); // get pointer to CPU array
	for (int y = 0; y < flowHeight; y++) {
		for (int x = 0; x < flowWidth; x++) {
			int idx = (y * flowWidth + x) * 4; // iterate over every cell in grid (RGBA)
			// X wind
			data[idx + 0] = ofSignedNoise(x * noiseScale, y * noiseScale, t * noiseSpeed);
			// data[idx + 0] = ofSignedNoise(x * noiseScale, y * noiseScale, t * noiseSpeed) * forceScale;
			// Y wind
			data[idx + 1] = ofSignedNoise(x * noiseScale, y * noiseScale, t * noiseSpeed + 100.0f);
			// data[idx + 1] = ofSignedNoise(x * noiseScale, y * noiseScale, t * noiseSpeed + 100.0f) * forceScale;
			// Z wind (unused)
			data[idx + 2] = 0.0f;
			// alpha to 1.0
			data[idx + 3] = 1.0f;
		}
	}
	velocityTex.loadData(velocityPixels); // move CPU wind grid to cpu texture

	// update fluid solver
	fluidFlow.addVelocity(velocityTex); // feed wind texture to solver
	fluidFlow.addDensity(densityFbo.getTexture()); // feed color emitter to solver
	fluidFlow.update(dt); // update simuilation state
}

//--------------------------------------------------------------
void ofApp::draw(){
	ofClear( 0,0,0,0); // black backdrop
//	ofClear(18, 12, 10, 255); //  dark umber backdrop?
	ofEnableBlendMode(OF_BLENDMODE_ALPHA);
	// ofSetColor(255, 255, 255, 255);
	fluidFlow.draw(0, 0, windowWidth, windowHeight);
}

//--------------------------------------------------------------
void ofApp::audioIn(ofSoundBuffer& input){
	micRaw = std::max(input.getRMSAmplitude(), micRaw * 0.93f);
}

//--------------------------------------------------------------
void ofApp::exit(){
	soundStream.close();
}