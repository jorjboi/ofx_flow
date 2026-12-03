#include "ofApp.h"

void ofApp::setup(){

	ofSetFrameRate(60);

	// create 3 different grid resolutions
	densityWidth = 1280; // full res
	densityHeight = 720;
	simulationWidth = densityWidth / 2; // half res for fluids physics on gpu
	simulationHeight = densityHeight / 2;
	flowWidth = 256;   // wind grid res
	flowHeight = 144;
	windowWidth = ofGetWindowWidth();
	windowHeight = ofGetWindowHeight();

	// initialize our ftFluidFlow (core 2D fluid simulation class)
	fluidFlow.setup(simulationWidth, simulationHeight, densityWidth, densityHeight);

	// disable smoke buoyancy
	fluidFlow.setBuoyancySigma(0.0);
	fluidFlow.setBuoyancyWeight(0.0);
	fluidFlow.setVorticity(2.5);        // creates tight curled vortices
	fluidFlow.setViscosityVel(0.0001);  // keeps swirls crispy ?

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
void ofApp::update() {

	// estimate current frame duration (1.0 / fps) and total elapsed time 
	float dt = 1.0 / 60.0;
	float t  = ofGetElapsedTimef();

	micAvg = ofLerp(micAvg, micRaw, 0.01); // moves average closer to raw mic input by 1% per frame
	float ratio = micRaw / std::max(micAvg, 0.002f); // compare current loudness against room average 
	float audio = ofClamp((ratio - 1.15) * 1.5, 0.0, 2.0); // boosts, map to 0.0 to 2.0

	// map audio into simulation
	float densityScale = 0.011 + audio * 0.012;
	float noiseScale   = 0.055;                
	float noiseSpeed   = 0.05;
	float forceScale   = 0.55 + audio * 2.2;

	// debugging
	// ofSetWindowTitle("raw:" + ofToString(micRaw, 4) + " avg:" + ofToString(micAvg, 4) + " audio:" + ofToString(audio, 2));

	static const ofColor palette[6] = { // rgb
		ofColor(246, 236, 208),
		ofColor(4,   24,  98),  
		ofColor(20,  165, 224), 
		ofColor(12,  74,  178), 
		ofColor(0,   118, 168), 
		ofColor(6,   42,  126)  
	};

	// 1) color emitter ---------------------------------------------------------------------
	densityFbo.begin();
	ofPushStyle();
	ofClear(0, 0, 0, 0);
    ofEnableBlendMode(OF_BLENDMODE_DISABLED);

	// draw 30 horizontal bands
	const int count = 30;
	for (int i = 0; i < count; i++) {
		// sample noise and maps it to left/right edges of screen on a different path
		float x = ofMap(ofNoise(t * 0.05 + i * 13.7), 0.2, 0.8, -100.0, densityWidth + 100.0);
		// spaces bands evenly from top to bottom and then add random offset
		float y = ((i + 0.5) / count) * densityHeight + ofSignedNoise(t * 0.06 + i * 7.3) * 50.0;

		float w = 140.0 + ofNoise(t * 0.04 + i * 3.1) * 180.0;
		float h = 10.0 + ofNoise(t * 0.04 + i * 5.9) * 28.0;

		const ofColor& c = palette[i % 7];
		float streakScale = densityScale; // scaled by audio gain

		// use audio level to stretch the shape/color if audio gain is over 30%
		// choose only certain streaks (Every 7th) to brighten & narrow on loud peaks
		if ((i % 7 == 0  || i % 3 == 0) && audio > 0.3) {
			float peak = (audio - 0.3) / 0.65; // boost a bit
			streakScale += peak * peak * 0.04; // sharp highlight without flooding 
			h *= 0.4f;                         // thin out the ribbon
		}
		ofSetColor(ofFloatColor((c.r / 255.0) * streakScale,
		                        (c.g / 255.0) * streakScale,
		                        (c.b / 255.0) * streakScale,
		                        streakScale));

		// Draw the shape!!							
		ofDrawEllipse(x, y, w, h);
	}

	// end off-screen drawing
	ofPopStyle();
	densityFbo.end(); 

	// 2) velocity field of 2D Perlin noise -------------------------------------
	float* data = velocityPixels.getData(); // get pointer to CPU array
	for (int y = 0; y < flowHeight; y++) {
		for (int x = 0; x < flowWidth; x++) {
			int idx = (y * flowWidth + x) * 4; // iterate over every cell in grid (RGBA)
			// X wind
			//data[idx + 0] = ofSignedNoise(x * noiseScale, y * noiseScale, t * noiseSpeed);
			data[idx + 0] = ofSignedNoise(x * noiseScale, y * noiseScale, t * noiseSpeed) * forceScale;
			// Y wind
			//. data[idx + 1] = ofSignedNoise(x * noiseScale, y * noiseScale, t * noiseSpeed + 100.0);
			data[idx + 1] = ofSignedNoise(x * noiseScale, y * noiseScale, t * noiseSpeed + 100.0) * forceScale;
			// Z wind (unused)
			data[idx + 2] = 0.0;
			// alpha to 1.0
			data[idx + 3] = 1.0;
		}
	}
	velocityTex.loadData(velocityPixels); // move CPU wind grid to gpu texture


	// 3) -------- update fluid solver ----------------------------------
	fluidFlow.addVelocity(velocityTex); // feed wind texture to solver
	fluidFlow.addDensity(densityFbo.getTexture()); // feed color emitter to solver
	fluidFlow.update(dt); // update simuilation state
}

//--------------------------------------------------------------
void ofApp::draw(){
	//ofClear( 0,0,0,0); // black backdrop
//	ofClear(18, 12, 10, 255); 
	//ofClear(12, 22, 36, 255);
	ofClear(6, 14, 52, 255);
	ofEnableBlendMode(OF_BLENDMODE_ALPHA);
	ofSetColor(255, 255, 255, 255);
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