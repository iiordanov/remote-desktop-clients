/**
 * Copyright (C) 2013- Iordan Iordanov
 * <p>
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 * <p>
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * <p>
 * You should have received a copy of the GNU General Public License
 * along with this software; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307,
 * USA.
 */


package com.undatech.opaque;

import android.content.ContentValues;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.SharedPreferences.Editor;
import android.util.Log;
import android.widget.ImageView;

import androidx.annotation.NonNull;

import com.iiordanov.bVNC.AbstractConnectionBean;
import com.iiordanov.bVNC.Constants;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.io.Reader;
import java.io.Serial;
import java.io.Serializable;
import java.util.Iterator;
import java.util.UUID;

public class ConnectionSettings extends AbstractConnectionBean implements Serializable {
    private static final String TAG = "ConnectionSettings";
    @Serial
    private static final long serialVersionUID = 1L;

    private String id = "";
    private String filename;
    private String connectionType = "";
    private String connectionConfigFile = null;
    private String hostname = "";
    private String vmname = "";
    private String user = "";
    private String password = "";
    private boolean keepPassword = false;
    private String otpCode = "";
    private String inputMethod = "DirectSwipePan";
    private boolean rotationEnabled = true;
    private boolean requestingNewDisplayResolution = true;
    private boolean audioPlaybackEnabled = false;
    private boolean usingCustomOvirtCa = false;
    private boolean sslStrict = true;
    private boolean usbEnabled = true;
    private String ovirtCaFile = "";
    private String ovirtCaData = "";
    private String layoutMap = "";
    private String scaleMode = "";
    private String screenshotFilename = UUID.randomUUID().toString() + ".png";
    private String x509KeySignature = "";

    private int extraKeysToggleType = Constants.EXTRA_KEYS_ON;

    private int rdpWidth = RemoteClientLibConstants.CUSTOM_GEOMETRY_DEFAULT_WIDTH;
    private int rdpHeight = RemoteClientLibConstants.CUSTOM_GEOMETRY_DEFAULT_HEIGHT;
    private int rdpResType = RemoteClientLibConstants.RDP_GEOM_SELECT_CUSTOM;

    private boolean useLastPositionToolbar = true;
    private int useLastPositionToolbarX;
    private int useLastPositionToolbarY;
    private boolean useLastPositionToolbarMoved = false;

    private boolean useDpadAsArrows = true;

    private static final String EPHEMERAL_FILENAME_SENTINEL = "ephemeral";

    public ConnectionSettings(String filename) {
        super();
        this.filename = filename;
    }

    /**
     * Returns the default-connection template used as the base configuration for
     * both file-initiated connections and newly added connections. Backed by the
     * existing default-settings store.
     */
    public static ConnectionSettings getDefaultConnectionTemplate(Context context) {
        ConnectionSettings template = new ConnectionSettings(RemoteClientLibConstants.DEFAULT_SETTINGS_FILE);
        template.loadFromSharedPreferences(context);
        return template;
    }

    /**
     * Returns a new connection seeded from the default-settings template,
     * persisted under {@code filename} (the caller's chosen identity), with a
     * unique screenshot filename. The template's own filename is the shared
     * default-settings store, so the caller MUST supply its own filename;
     * otherwise a later save() would overwrite the default template.
     * Mirrors {@code ConnectionBean.newConnectionFromDefaultTemplate}.
     */
    public static ConnectionSettings newConnectionFromDefaultTemplate(Context context, String filename) {
        ConnectionSettings connection = getDefaultConnectionTemplate(context);
        connection.setFilename(filename);
        connection.setScreenshotFilename(UUID.randomUUID().toString() + ".png");
        return connection;
    }

    /** Ephemeral counterpart of {@link #newConnectionFromDefaultTemplate}. */
    public static ConnectionSettings newEphemeralFromDefaultTemplate(Context context, String configFileName) {
        ConnectionSettings connection = newConnectionFromDefaultTemplate(context, EPHEMERAL_FILENAME_SENTINEL);
        connection.markEphemeralForFileRun(configFileName);
        return connection;
    }

    /**
     * Exports preferences to a file.
     *
     * @param connections  space separated list of connections
     * @param outputStream output stream to save to
     */
    public static void exportPrefsToFile(
            Context context, String connections, OutputStream outputStream
    ) throws JSONException, IOException {
        Log.d(TAG, "Exporting settings to file");
        connections += " " + RemoteClientLibConstants.DEFAULT_SETTINGS_FILE;
        String[] preferenceFiles = connections.split(" ");
        JSONObject allPrefs = new JSONObject();

        for (String file : preferenceFiles) {
            SharedPreferences sp = context.getSharedPreferences(file, Context.MODE_PRIVATE);
            JSONObject prefs = new JSONObject(sp.getAll());
            prefs.put("password", "");
            allPrefs.put(file, prefs);
        }

        PrintWriter writer = new PrintWriter(
                new BufferedWriter(
                        new OutputStreamWriter(outputStream)
                )
        );
        writer.print(allPrefs);
        writer.close();
    }

    /**
     * Imports preferences from a file.
     *
     * @return connection list as a space separated string
     */
    public static String importPrefsFromFile(Context context, Reader r) throws IOException, JSONException {
        Log.d(TAG, "Importing settings");
        BufferedReader reader = new BufferedReader(r);
        StringBuilder connections = new StringBuilder();
        StringBuilder sb = new StringBuilder();
        String line;
        while ((line = reader.readLine()) != null) {
            sb.append(line);
        }
        reader.close();

        JSONObject allPrefs = new JSONObject(sb.toString());
        Iterator<String> allPrefsItr = allPrefs.keys();
        while (allPrefsItr.hasNext()) {
            String file = allPrefsItr.next();
            SharedPreferences sp = context.getSharedPreferences(file, Context.MODE_PRIVATE);
            Editor editor = sp.edit();

            JSONObject settings = allPrefs.getJSONObject(file);

            Iterator<String> keysItr = settings.keys();
            while (keysItr.hasNext()) {
                String key = keysItr.next();
                Object value = settings.get(key);

                if (value instanceof String s) {
                    editor.putString(key, s);
                } else if (value instanceof Integer i) {
                    editor.putInt(key, i);
                } else if (value instanceof Boolean b) {
                    editor.putBoolean(key, b);
                } else if (value instanceof Float v) {
                    editor.putFloat(key, v);
                } else if (value instanceof Long l) {
                    editor.putLong(key, l);
                }
            }
            if (!file.equals(RemoteClientLibConstants.DEFAULT_SETTINGS_FILE)) {
                connections.append(" ").append(file);
            }
            editor.apply();
        }

        return connections.toString().trim();
    }

    public static void importSettingsFromJsonToSharedPrefs(InputStream fin, Context context) {
        try {
            Reader reader = new InputStreamReader(fin);
            String connections = ConnectionSettings.importPrefsFromFile(context, reader);
            SharedPreferences sp = context.getSharedPreferences("generalSettings", Context.MODE_PRIVATE);
            SharedPreferences.Editor editor = sp.edit();
            editor.putString("connections", connections);
            editor.apply();
        } catch (JSONException e) {
            Log.e(TAG, "JSON Exception while importing settings " + e.getLocalizedMessage() + " " + Log.getStackTraceString(e));
        } catch (IOException e) {
            Log.e(TAG, "IO Exception while importing settings " + e.getLocalizedMessage() + " " + Log.getStackTraceString(e));
        }
    }

    public static void exportSettingsFromSharedPrefsToJson(OutputStream outputStream, Context context) {
        SharedPreferences sp = context.getSharedPreferences("generalSettings", Context.MODE_PRIVATE);
        String connections = sp.getString("connections", null);
        try {
            ConnectionSettings.exportPrefsToFile(context, connections, outputStream);
        } catch (JSONException e) {
            Log.e(TAG, "JSON Exception while exporting settings " + e.getLocalizedMessage() + " " + Log.getStackTraceString(e));
        } catch (IOException e) {
            Log.e(TAG, "IO Exception while exporting settings " + e.getLocalizedMessage() + " " + Log.getStackTraceString(e));
        }
    }

    @NonNull
    @Override
    public String getLabel() {
        String address = this.getAddress();
        if (!"".equals(this.getUserName())) {
            address = this.getUserName() + "\n" + address;
        }
        String vmName = getVmname();
        String res = address;
        if (!"".equals(vmName)) {
            res = vmName + "\n" + address;
        }
        return res;
    }

    @Override
    public String getId() {
        return getRuntimeId();
    }

    @Override
    public String getRuntimeId() {
        return id;
    }

    @Override
    public void setRuntimeId(String id) {
        this.id = id;
    }

    @Override
    public String getNickname() {
        return null;
    }

    @Override
    public void setNickname(String nickname) {

    }

    @Override
    public String getConnectionTypeString() {
        return connectionType;
    }

    @Override
    public void setConnectionTypeString(String connectionType) {
        this.connectionType = connectionType;
    }

    @Override
    public int getConnectionType() {
        return 0;
    }

    @Override
    public void setConnectionType(int connectionType) {
    }

    @Override
    public String getConnectionConfigFile() {
        return this.connectionConfigFile;
    }

    @Override
    public void setConnectionConfigFile(String connectionConfigFile) {
        this.connectionConfigFile = connectionConfigFile;
    }

    @Override
    public String getInputMode() {
        return getInputMethod();
    }

    @Override
    public void setInputMode(String inputMode) {
        setInputMethod(inputMode);
    }

    public String getInputMethod() {
        return inputMethod;
    }

    public void setInputMethod(String inputMethod) {
        this.inputMethod = inputMethod;
    }

    @Override
    public int getExtraKeysToggleType() {
        return extraKeysToggleType;
    }

    @Override
    public void setExtraKeysToggleType(int extraKeysToggleType) {
        this.extraKeysToggleType = extraKeysToggleType;
    }

    @Override
    public String getHostname() {
        return hostname;
    }

    @Override
    public void setHostname(String hostname) {
        this.hostname = hostname;
    }

    @Override
    public String getVmname() {
        return vmname.trim();
    }

    @Override
    public void setVmname(String vmname) {
        this.vmname = vmname;
    }

    @Override
    public String getUserName() {
        return getUser();
    }

    @Override
    public void setUserName(String user) {
        setUser(user);
    }

    public String getUser() {
        return user;
    }

    public void setUser(String user) {
        this.user = user;
    }

    @Override
    public String getPassword() {
        return password;
    }

    @Override
    public void setPassword(String password) {
        this.password = password;
    }

    @Override
    public boolean getKeepPassword() {
        return keepPassword;
    }

    @Override
    public void setKeepPassword(boolean keepPassword) {
        this.keepPassword = keepPassword;
    }

    @Override
    public String getOtpCode() {
        return otpCode;
    }

    @Override
    public void setOtpCode(String otpCode) {
        this.otpCode = otpCode;
    }

    @Override
    public String getFilename() {
        return filename;
    }

    @Override
    public void setFilename(String filename) {
        this.filename = filename;
    }

    @Override
    public boolean isRotationEnabled() {
        return rotationEnabled;
    }

    @Override
    public void setRotationEnabled(boolean rotationEnabled) {
        this.rotationEnabled = rotationEnabled;
    }

    @Override
    public boolean isRequestingNewDisplayResolution() {
        return requestingNewDisplayResolution;
    }

    @Override
    public void setRequestingNewDisplayResolution(
            boolean requestingNewDisplayResolution) {
        this.requestingNewDisplayResolution = requestingNewDisplayResolution;
    }

    @Override
    public boolean isAudioPlaybackEnabled() {
        return audioPlaybackEnabled;
    }

    @Override
    public void setAudioPlaybackEnabled(boolean audioPlaybackEnabled) {
        this.audioPlaybackEnabled = audioPlaybackEnabled;
    }

    @Override
    public boolean isUsingCustomOvirtCa() {
        return usingCustomOvirtCa;
    }

    @Override
    public void setUsingCustomOvirtCa(boolean useCustomCa) {
        this.usingCustomOvirtCa = useCustomCa;
    }

    @Override
    public boolean isSslStrict() {
        return sslStrict;
    }

    @Override
    public void setSslStrict(boolean sslStrict) {
        this.sslStrict = sslStrict;
    }

    @Override
    public boolean isUsbEnabled() {
        return usbEnabled;
    }

    @Override
    public void setUsbEnabled(boolean usbEnabled) {
        this.usbEnabled = usbEnabled;
    }

    @Override
    public String getOvirtCaFile() {
        return ovirtCaFile;
    }

    @Override
    public void setOvirtCaFile(String ovirtCaFile) {
        this.ovirtCaFile = ovirtCaFile;
    }

    @Override
    public String getOvirtCaData() {
        return ovirtCaData;
    }

    @Override
    public void setOvirtCaData(String ovirtCaData) {
        this.ovirtCaData = ovirtCaData;
    }

    @Override
    public String getLayoutMap() {
        return layoutMap;
    }

    @Override
    public void setLayoutMap(String layoutMap) {
        this.layoutMap = layoutMap;
    }

    @Override
    public boolean getUseLastPositionToolbar() {
        return useLastPositionToolbar;
    }

    @Override
    public void setUseLastPositionToolbar(boolean useLastPositionToolbar) {
        this.useLastPositionToolbar = useLastPositionToolbar;
    }

    @Override
    public int getUseLastPositionToolbarX() {
        return useLastPositionToolbarX;
    }

    @Override
    public void setUseLastPositionToolbarX(int useLastPositionToolbarX) {
        this.useLastPositionToolbarX = useLastPositionToolbarX;
    }

    @Override
    public int getUseLastPositionToolbarY() {
        return useLastPositionToolbarY;
    }

    @Override
    public void setUseLastPositionToolbarY(int useLastPositionToolbarY) {
        this.useLastPositionToolbarY = useLastPositionToolbarY;
    }

    @Override
    public boolean getPreferSendingUnicode() {
        // Not used for Opaque
        return false;
    }

    @Override
    public void setPreferSendingUnicode(boolean preferSendingUnicode) {
        // Not used for Opaque
    }

    @Override
    public String getExternalId() {
        return null;
    }

    @Override
    public void setExternalId(String gen_externalId) {

    }

    @Override
    public boolean getRequiresVpn() {
        return false;
    }

    @Override
    public void setRequiresVpn(boolean gen_requiresVpn) {

    }

    @Override
    public String getVpnUriScheme() {
        return null;
    }

    @Override
    public void setVpnUriScheme(String gen_vpnUriScheme) {

    }

    @Override
    public boolean getRdpGatewayEnabled() {
        return false;
    }

    @Override
    public void setRdpGatewayEnabled(boolean gen_rdpGatewayEnabled) {

    }

    @Override
    public String getRdpGatewayHostname() {
        return null;
    }

    @Override
    public void setRdpGatewayHostname(String rdpGatewayHostname) {

    }

    @Override
    public int getRdpGatewayPort() {
        return 0;
    }

    @Override
    public void setRdpGatewayPort(int rdpGatewayPort) {

    }

    @Override
    public String getRdpGatewayUsername() {
        return null;
    }

    @Override
    public void setRdpGatewayUsername(String rdpGatewayUsername) {

    }

    @Override
    public String getRdpGatewayDomain() {
        return null;
    }

    @Override
    public void setRdpGatewayDomain(String rdpGatewayDomain) {

    }

    @Override
    public String getRdpGatewayPassword() {
        return null;
    }

    @Override
    public void setRdpGatewayPassword(String rdpGatewayPassword) {

    }

    @Override
    public boolean getKeepRdpGatewayPassword() {
        return false;
    }

    @Override
    public void setKeepRdpGatewayPassword(boolean keepRdpGatewayPassword) {

    }

    @Override
    public boolean getUseLastPositionToolbarMoved() {
        return useLastPositionToolbarMoved;
    }

    @Override
    public void setUseLastPositionToolbarMoved(boolean useLastPositionToolbarMoved) {
        this.useLastPositionToolbarMoved = useLastPositionToolbarMoved;
    }

    @Override
    public void saveAndWriteRecent(boolean saveEmpty, Context c) {
        save(c);
    }

    @Override
    public void save(Context context) {
        this.saveToSharedPreferences(context);
    }

    public void saveToSharedPreferences(Context context) {
        if (ephemeral) {
            Log.d(TAG, "Skipping save: ephemeral connection (" + filename + ")");
            return;
        }
        Log.d(TAG, "Saving settings to file: " + filename);
        SharedPreferences sp = context.getSharedPreferences(filename, Context.MODE_PRIVATE);
        Editor editor = sp.edit();
        editor.putString("connectionType", connectionType);
        editor.putString("hostname", hostname);
        editor.putString("vmname", vmname);
        editor.putString("user", user);
        if (keepPassword) {
            editor.putString("password", password);
        } else {
            editor.putString("password", "");
        }
        editor.putBoolean("keepPassword", keepPassword);
        editor.putInt("extraKeysToggleType", extraKeysToggleType);
        editor.putString("inputMethod", inputMethod);
        editor.putBoolean("rotationEnabled", rotationEnabled);
        editor.putBoolean("requestingNewDisplayResolution", requestingNewDisplayResolution);
        editor.putBoolean("audioEnabled", audioPlaybackEnabled);
        editor.putBoolean("usingCustomCa", usingCustomOvirtCa);
        editor.putBoolean("sslStrict", sslStrict);
        editor.putBoolean("usbEnabled", usbEnabled);
        editor.putString("ovirtCaData", ovirtCaData);
        editor.putString("layoutMap", layoutMap);
        editor.putString("scaleMode", scaleMode);
        editor.putString("x509KeySignature", x509KeySignature);
        editor.putString("screenshotFilename", screenshotFilename);
        editor.putInt("rdpWidth", rdpWidth);
        editor.putInt("rdpHeight", rdpHeight);
        editor.putInt("rdpResType", rdpResType);
        editor.putBoolean("useLastPositionToolbar", useLastPositionToolbar);
        editor.putInt("useLastPositionToolbarX", useLastPositionToolbarX);
        editor.putInt("useLastPositionToolbarY", useLastPositionToolbarY);
        if (useLastPositionToolbar) {
            editor.putBoolean("useLastPositionToolbarMoved", useLastPositionToolbarMoved);
        } else {
            editor.putBoolean("useLastPositionToolbarMoved", false);
        }
        editor.putBoolean("useDpadAsArrows", useDpadAsArrows);
        editor.apply();
        // Make sure the CA gets saved to a file if necessary.
        ovirtCaFile = saveCaToFile(context, ovirtCaData);
    }

    @Override
    public void load(Context context) {
        loadFromSharedPreferences(context);
    }

    @Override
    public String getAddress() {
        return getHostname();
    }

    @Override
    public void setAddress(String address) {
        setHostname(address);
    }

    @Override
    public int getPort() {
        return 0;
    }

    @Override
    public void setPort(int port) {

    }

    @Override
    public int getTlsPort() {
        return 0;
    }

    @Override
    public void setTlsPort(int port) {

    }

    @Override
    public ImageView.ScaleType getScaleMode() {
        return ImageView.ScaleType.valueOf(scaleMode);
    }

    @Override
    public void setScaleMode(ImageView.ScaleType value) {
        scaleMode = value.toString();
    }

    @Override
    public int getRdpResType() {
        return rdpResType;
    }

    @Override
    public void setRdpResType(int rdpResType) {
        this.rdpResType = rdpResType;
    }

    @Override
    public boolean getFollowMouse() {
        return false;
    }

    @Override
    public void setFollowMouse(boolean followMouse) {

    }

    @Override
    public boolean getFollowPan() {
        return false;
    }

    @Override
    public void setFollowPan(boolean followPan) {

    }

    @Override
    public long getLastMetaKeyId() {
        return 0;
    }

    @Override
    public void setLastMetaKeyId(long lastMetaKeyId) {

    }

    @Override
    public boolean getUseDpadAsArrows() {
        return useDpadAsArrows;
    }

    @Override
    public void setUseDpadAsArrows(boolean useDpadAsArrows) {
        this.useDpadAsArrows = useDpadAsArrows;
    }

    @Override
    public String getColorModel() {
        return null;
    }

    @Override
    public void setColorModel(String colorModel) {

    }

    @Override
    public boolean getRotateDpad() {
        return false;
    }

    @Override
    public void setRotateDpad(boolean rotateDpad) {

    }

    @Override
    public String getIdHash() {
        return null;
    }

    @Override
    public void setIdHash(String idHash) {

    }

    @Override
    public int getIdHashAlgorithm() {
        return 0;
    }

    @Override
    public void setIdHashAlgorithm(int idHashAlgorithm) {

    }

    @Override
    public int getPrefEncoding() {
        return 0;
    }

    @Override
    public void setPrefEncoding(int prefEncoding) {

    }

    @Override
    public boolean getUseRepeater() {
        return false;
    }

    @Override
    public void setUseRepeater(boolean useRepeater) {

    }

    @Override
    public String getRepeaterId() {
        return null;
    }

    @Override
    public void setRepeaterId(String repeaterId) {

    }

    public void loadFromSharedPreferences(Context context) {
        Log.d(TAG, "Loading settings from file: " + filename);
        SharedPreferences sp = context.getSharedPreferences(filename, Context.MODE_PRIVATE);
        connectionType = sp.getString("connectionType", "").trim();
        hostname = sp.getString("hostname", "").trim();
        vmname = sp.getString("vmname", "").trim();
        user = sp.getString("user", "").trim();
        password = sp.getString("password", "");
        keepPassword = sp.getBoolean("keepPassword", false);
        // keepPassword field did not exist before, set it to default False but we can assume if
        // password field is set, the user intended to save the password and we can assume
        // keepPassword should be set to true when loading a connection
        if (!sp.contains("keepPassword") && !password.isEmpty()) {
            keepPassword = true;
        }
        x509KeySignature = sp.getString("x509KeySignature", "").trim();
        screenshotFilename = sp.getString("screenshotFilename", UUID.randomUUID().toString() + ".png").trim();
        loadAdvancedSettings(context, filename);
    }

    public void loadAdvancedSettings(Context context, String file) {
        SharedPreferences sp = context.getSharedPreferences(file, Context.MODE_PRIVATE);
        extraKeysToggleType = sp.getInt("extraKeysToggleType", Constants.EXTRA_KEYS_ON);
        inputMethod = sp.getString("inputMethod", "DirectSwipePan").trim();
        audioPlaybackEnabled = sp.getBoolean("audioEnabled", false);
        rotationEnabled = sp.getBoolean("rotationEnabled", true);
        requestingNewDisplayResolution = sp.getBoolean("requestingNewDisplayResolution", true);
        usingCustomOvirtCa = sp.getBoolean("usingCustomCa", false);
        sslStrict = sp.getBoolean("sslStrict", true);
        usbEnabled = sp.getBoolean("usbEnabled", true);
        ovirtCaData = sp.getString("ovirtCaData", "").trim();
        layoutMap = sp.getString("layoutMap", RemoteClientLibConstants.DEFAULT_LAYOUT_MAP).trim();
        scaleMode = sp.getString("scaleMode", ImageView.ScaleType.MATRIX.toString()).trim();
        rdpWidth = sp.getInt("rdpWidth", RemoteClientLibConstants.CUSTOM_GEOMETRY_DEFAULT_WIDTH);
        rdpHeight = sp.getInt("rdpHeight", RemoteClientLibConstants.CUSTOM_GEOMETRY_DEFAULT_HEIGHT);
        rdpResType = sp.getInt("rdpResType", RemoteClientLibConstants.RDP_GEOM_SELECT_CUSTOM);
        useLastPositionToolbar = sp.getBoolean("useLastPositionToolbar", true);
        useLastPositionToolbarX = sp.getInt("useLastPositionToolbarX", 0);
        useLastPositionToolbarY = sp.getInt("useLastPositionToolbarY", 0);
        useLastPositionToolbarMoved = sp.getBoolean("useLastPositionToolbarMoved", false);
        useDpadAsArrows = sp.getBoolean("useDpadAsArrows", true);
        // Make sure the CAs get saved to files if necessary.
        ovirtCaFile = saveCaToFile(context, ovirtCaData);
    }

    /**
     * Saves provided CA to a file if it doesn't exist already, and returns file name
     * if it was saved or it already exists. Returns "" if caCertData is empty or an error
     * occurred.
     */
    public String saveCaToFile(Context context, String caCertData) {
        String fileName;
        // Write out CA to file if it doesn't exist.
        try {
            // Write out a unique file containing the cert and return the path.
            fileName = context.getFilesDir() + "/ca" + caCertData.hashCode() + ".crt";
            File file = new File(fileName);
            if (!file.exists()) {
                Log.d(TAG, "Writing out CA to file: " + fileName);
                PrintWriter fout = new PrintWriter(fileName);
                fout.println(caCertData);
                fout.close();
            } else {
                Log.d(TAG, "File already exists: " + fileName);
            }
        } catch (FileNotFoundException e) {
            fileName = "";
        }
        return fileName;
    }

    @Override
    public void populateFromContentValues(ContentValues values) {

    }

    @Override
    public boolean isReadyForConnection() {
        return true;
    }

    @Override
    public void setReadyForConnection(boolean readyToBeSaved) {

    }

    @Override
    public boolean isReadyToBeSaved() {
        return false;
    }

    @Override
    public void setReadyToBeSaved(boolean readyToBeSaved) {

    }

    @Override
    public void determineIfReadyForConnection(int secType) {

    }

    @Override
    public String getCaCert() {
        return null;
    }

    @Override
    public void setCaCert(String caCert) {

    }

    @Override
    public String getCaCertPath() {
        return null;
    }

    @Override
    public void setCaCertPath(String caCertPath) {

    }

    @Override
    public String getCertSubject() {
        return null;
    }

    @Override
    public void setCertSubject(String certSubject) {

    }

    @Override
    public String getRdpDomain() {
        return null;
    }

    @Override
    public void setRdpDomain(String rdpDomain) {

    }

    @Override
    public int getRdpWidth() {
        return rdpWidth;
    }

    @Override
    public void setRdpWidth(int rdpWidth) {
        this.rdpWidth = RemoteClientLibConstants.clampCustomGeometryDimension(rdpWidth,
                RemoteClientLibConstants.CUSTOM_GEOMETRY_MIN_WIDTH);
    }

    @Override
    public int getRdpHeight() {
        return rdpHeight;
    }

    @Override
    public void setRdpHeight(int rdpHeight) {
        this.rdpHeight = RemoteClientLibConstants.clampCustomGeometryDimension(rdpHeight,
                RemoteClientLibConstants.CUSTOM_GEOMETRY_MIN_HEIGHT);
    }

    @Override
    public int getRdpSecurity() {
        return 0;
    }

    @Override
    public void setRdpSecurity(int rdpSecurity) {
    }

    @Override
    public boolean getEnableGlyphCache() {
        return false;
    }

    @Override
    public void setEnableGlyphCache(boolean enableGlyphCache) {
    }

    @Override
    public boolean getInvisible() {
        return false;
    }

    @Override
    public void setInvisible(boolean invisible) {
    }

    @Override
    public int getRdpColor() {
        return 0;
    }

    @Override
    public void setRdpColor(int rdpColor) {

    }

    @Override
    public boolean getRemoteFx() {
        return false;
    }

    @Override
    public void setRemoteFx(boolean remoteFx) {

    }

    @Override
    public boolean getDesktopBackground() {
        return false;
    }

    @Override
    public void setDesktopBackground(boolean desktopBackground) {

    }

    @Override
    public boolean getFontSmoothing() {
        return false;
    }

    @Override
    public void setFontSmoothing(boolean fontSmoothing) {

    }

    @Override
    public boolean getDesktopComposition() {
        return false;
    }

    @Override
    public void setDesktopComposition(boolean desktopComposition) {

    }

    @Override
    public boolean getWindowContents() {
        return false;
    }

    @Override
    public void setWindowContents(boolean windowContents) {

    }

    @Override
    public boolean getMenuAnimation() {
        return false;
    }

    @Override
    public void setMenuAnimation(boolean menuAnimation) {

    }

    @Override
    public boolean getVisualStyles() {
        return false;
    }

    @Override
    public void setVisualStyles(boolean visualStyles) {

    }

    @Override
    public boolean getRedirectSdCard() {
        return false;
    }

    @Override
    public void setRedirectSdCard(boolean redirectSdCard) {

    }

    @Override
    public boolean getConsoleMode() {
        return false;
    }

    @Override
    public void setConsoleMode(boolean consoleMode) {

    }

    @Override
    public boolean getEnableSound() {
        return false;
    }

    @Override
    public void setEnableSound(boolean enableSound) {

    }

    @Override
    public boolean getEnableRecording() {
        return false;
    }

    @Override
    public void setEnableRecording(boolean enableRecording) {

    }

    @Override
    public int getRemoteSoundType() {
        return 0;
    }

    @Override
    public void setRemoteSoundType(int remoteSoundType) {

    }

    @Override
    public boolean getViewOnly() {
        return false;
    }

    @Override
    public void setViewOnly(boolean viewOnly) {

    }

    @Override
    public long getForceFull() {
        return 0;
    }

    @Override
    public void setForceFull(long forceFull) {

    }

    @Override
    public int getUseLocalCursor() {
        return 0;
    }

    @Override
    public void setUseLocalCursor(int useLocalCursor) {

    }

    @Override
    public String getSshServer() {
        return null;
    }

    @Override
    public void setSshServer(String sshServer) {

    }

    @Override
    public int getSshPort() {
        return 0;
    }

    @Override
    public void setSshPort(int sshPort) {

    }

    @Override
    public String getSshUser() {
        return null;
    }

    @Override
    public void setSshUser(String sshUser) {

    }

    @Override
    public String getSshPassword() {
        return null;
    }

    @Override
    public void setSshPassword(String sshPassword) {

    }

    @Override
    public boolean getKeepSshPassword() {
        return false;
    }

    @Override
    public void setKeepSshPassword(boolean keepSshPassword) {

    }

    @Override
    public String getSshPubKey() {
        return null;
    }

    @Override
    public void setSshPubKey(String sshPubKey) {

    }

    @Override
    public String getSshPrivKey() {
        return null;
    }

    @Override
    public void setSshPrivKey(String sshPrivKey) {

    }

    @Override
    public String getSshPassPhrase() {
        return null;
    }

    @Override
    public void setSshPassPhrase(String sshPassPhrase) {

    }

    @Override
    public boolean getUseSshPubKey() {
        return false;
    }

    @Override
    public void setUseSshPubKey(boolean useSshPubKey) {

    }

    @Override
    public int getSshRemoteCommandOS() {
        return 0;
    }

    @Override
    public void setSshRemoteCommandOS(int sshRemoteCommandOS) {

    }

    @Override
    public int getSshRemoteCommandType() {
        return 0;
    }

    @Override
    public void setSshRemoteCommandType(int sshRemoteCommandType) {

    }

    @Override
    public int getAutoXType() {
        return 0;
    }

    @Override
    public void setAutoXType(int autoXType) {

    }

    @Override
    public String getAutoXCommand() {
        return null;
    }

    @Override
    public void setAutoXCommand(String autoXCommand) {

    }

    @Override
    public boolean getAutoXEnabled() {
        return false;
    }

    @Override
    public void setAutoXEnabled(boolean autoXEnabled) {

    }

    @Override
    public int getAutoXResType() {
        return 0;
    }

    @Override
    public void setAutoXResType(int autoXResType) {

    }

    @Override
    public int getAutoXWidth() {
        return 0;
    }

    @Override
    public void setAutoXWidth(int autoXWidth) {

    }

    @Override
    public int getAutoXHeight() {
        return 0;
    }

    @Override
    public void setAutoXHeight(int autoXHeight) {

    }

    @Override
    public String getAutoXSessionProg() {
        return null;
    }

    @Override
    public void setAutoXSessionProg(String autoXSessionProg) {

    }

    @Override
    public int getAutoXSessionType() {
        return 0;
    }

    @Override
    public void setAutoXSessionType(int autoXSessionType) {

    }

    @Override
    public boolean getAutoXUnixpw() {
        return false;
    }

    @Override
    public void setAutoXUnixpw(boolean autoXUnixpw) {

    }

    @Override
    public boolean getAutoXUnixAuth() {
        return false;
    }

    @Override
    public void setAutoXUnixAuth(boolean autoXUnixAuth) {

    }

    @Override
    public String getAutoXRandFileNm() {
        return null;
    }

    @Override
    public void setAutoXRandFileNm(String autoXRandFileNm) {

    }

    @Override
    public String getSshRemoteCommand() {
        return null;
    }

    @Override
    public void setSshRemoteCommand(String sshRemoteCommand) {

    }

    @Override
    public int getSshRemoteCommandTimeout() {
        return 0;
    }

    @Override
    public void setSshRemoteCommandTimeout(int sshRemoteCommandTimeout) {

    }

    @Override
    public boolean getUseSshRemoteCommand() {
        return false;
    }

    @Override
    public void setUseSshRemoteCommand(boolean useSshRemoteCommand) {

    }

    @Override
    public String getSshHostKey() {
        return null;
    }

    @Override
    public void setSshHostKey(String sshHostKey) {

    }

    @Override
    public long getMetaListId() {
        return 0;
    }

    @Override
    public void setMetaListId(long metaListId) {

    }

    @Override
    public String getScreenshotFilename() {
        return screenshotFilename;
    }

    @Override
    public void setScreenshotFilename(String screenshotFilename) {
        this.screenshotFilename = screenshotFilename;
    }

    @Override
    public String getX509KeySignature() {
        return x509KeySignature;
    }

    @Override
    public void setX509KeySignature(String x509KeySignature) {
        this.x509KeySignature = x509KeySignature;
    }

    @Override
    public boolean getEnableGfx() {
        return false;
    }

    @Override
    public void setEnableGfx(boolean enableGfx) {
    }

    @Override
    public boolean getEnableGfxH264() {
        return false;
    }

    @Override
    public void setEnableGfxH264(boolean enableGfxH264) {
    }

    @Override
    public int getDesktopScalePercentage() {
        return 0;
    }

    @Override
    public void setDesktopScalePercentage(int desktopScalePercentage) {
    }

    @Override
    public String getClientAuthPubKey() {
        return null;
    }

    @Override
    public void setClientAuthPubKey(String clientAuthPubKey) {
    }

    @Override
    public String getClientAuthPrivKey() {
        return null;
    }

    @Override
    public void setClientAuthPrivKey(String clientAuthPrivKey) {
    }

    @Override
    public String getClientAuthPassPhrase() {
        return null;
    }

    @Override
    public void setClientAuthPassPhrase(String clientAuthPassPhrase) {
    }

    @Override
    public boolean getClientAuthEnabled() {
        return false;
    }

    @Override
    public void setClientAuthEnabled(boolean clientAuthEnabled) {
    }

    @Override
    public String getSvncPassphrase() {
        return null;
    }

    @Override
    public void setSvncPassphrase(String svncPassphrase) {
    }

    @Override
    public boolean getSvncEnabled() {
        return false;
    }

    @Override
    public void setSvncEnabled(boolean svncEnabled) {
    }

    @Override
    public boolean getKeepSvncPassphrase() {
        return false;
    }

    @Override
    public void setKeepSvncPassphrase(boolean keepSvncPassphrase) {
    }
}
