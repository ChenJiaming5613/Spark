package com.jiamingchen.spark;

import org.libsdl.app.SDLActivity;

// reference: https://github.com/libsdl-org/SDL_helloworld
public class MainActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", BuildConfig.NATIVE_LIB_NAME };
    }
}