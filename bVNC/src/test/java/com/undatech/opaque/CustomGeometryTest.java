package com.undatech.opaque;

import static org.junit.Assert.assertEquals;

import org.junit.Test;

/**
 * Custom remote display geometry: fresh installs default to 1024x768 and every path
 * clamps stored and handed-out dimensions to the protocol minimum.
 */
public class CustomGeometryTest {

    @Test
    public void clampsUnsetAndUndersizedDimensionsUpToTheMinimum() {
        int min = RemoteClientLibConstants.CUSTOM_GEOMETRY_MIN_WIDTH;
        assertEquals(min, RemoteClientLibConstants.clampCustomGeometryDimension(0, min));
        assertEquals(min, RemoteClientLibConstants.clampCustomGeometryDimension(-100, min));
        assertEquals(min, RemoteClientLibConstants.clampCustomGeometryDimension(min - 1, min));
        assertEquals(min, RemoteClientLibConstants.clampCustomGeometryDimension(min, min));
        assertEquals(1024, RemoteClientLibConstants.clampCustomGeometryDimension(1024, min));
    }

    @Test
    public void newConnectionDefaultsToTheSafeCustomGeometry() {
        ConnectionSettings connection = new ConnectionSettings("test.vnc");
        assertEquals(RemoteClientLibConstants.CUSTOM_GEOMETRY_DEFAULT_WIDTH, connection.getRdpWidth());
        assertEquals(RemoteClientLibConstants.CUSTOM_GEOMETRY_DEFAULT_HEIGHT, connection.getRdpHeight());
    }

    @Test
    public void settersRefuseToStoreDimensionsBelowTheMinimum() {
        ConnectionSettings connection = new ConnectionSettings("test.vnc");
        connection.setRdpWidth(0);
        connection.setRdpHeight(37);
        assertEquals(RemoteClientLibConstants.CUSTOM_GEOMETRY_MIN_WIDTH, connection.getRdpWidth());
        assertEquals(RemoteClientLibConstants.CUSTOM_GEOMETRY_MIN_HEIGHT, connection.getRdpHeight());
        connection.setRdpWidth(1920);
        connection.setRdpHeight(1080);
        assertEquals(1920, connection.getRdpWidth());
        assertEquals(1080, connection.getRdpHeight());
    }
}
