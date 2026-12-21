#include "MPU6050_Lib.h"

MPU6050_Lib::MPU6050_Lib() {
    // Valores por defecto
    ax_offset = ay_offset = az_offset = 0;
    gx_offset = gy_offset = gz_offset = 0;
    ax_gain = ay_gain = az_gain = 4096.0;
    gx_gain = gy_gain = gz_gain = 16.384;
    
    twoKp = 2.0f * 0.5f;
    twoKi = 2.0f * 0.0f;
    q0 = 1.0f; q1 = 0.0f; q2 = 0.0f; q3 = 0.0f;
    integralFBx = integralFBy = integralFBz = 0.0f;
    sampleFreq = 100.0f; // 100 Hz por defecto
    lastUpdate = 0;  // ← INICIALIZAR A CERO
    deviceAddress = 0x68;
}

bool MPU6050_Lib::begin(uint8_t address) {
    deviceAddress = address;
    Wire.begin();
    
    // Verificar comunicación
    if (readByte(MPU6050_RA_WHO_AM_I) != 0x68) {
        return false;
    }
    
    // Reset device
    writeByte(MPU6050_RA_PWR_MGMT_1, 0x80);
    delay(100);
    
    // Wake up device and select clock source
    writeByte(MPU6050_RA_PWR_MGMT_1, 0x01);
    delay(100);
    
    // Configurar gyroscopio (2000°/s)
    writeByte(MPU6050_RA_GYRO_CONFIG, 0x18);
    
    // Configurar acelerómetro (±8g)
    writeByte(MPU6050_RA_ACCEL_CONFIG, 0x10);
    
    // Configurar filtro digital
    writeByte(MPU6050_RA_CONFIG, 0x00);
    
    // Configurar tasa de muestreo
    writeByte(MPU6050_RA_SMPLRT_DIV, 0x00);
    
    return true;
}

void MPU6050_Lib::setOffsets(int16_t ax, int16_t ay, int16_t az, 
                           int16_t gx, int16_t gy, int16_t gz) {
    ax_offset = ax;
    ay_offset = ay;
    az_offset = az;
    gx_offset = gx;
    gy_offset = gy;
    gz_offset = gz;
}

void MPU6050_Lib::setGains(float ax_g, float ay_g, float az_g, 
                          float gx_g, float gy_g, float gz_g) {
    ax_gain = ax_g;
    ay_gain = ay_g;
    az_gain = az_g;
    gx_gain = gx_g;
    gy_gain = gy_g;
    gz_gain = gz_g;
}

void MPU6050_Lib::readSensorData() {
    uint8_t data_org[14];
    readBytes(MPU6050_RA_ACCEL_XOUT_H, 14, &data_org[0]);

    AcX = data_org[0] << 8 | data_org[1];
    AcY = data_org[2] << 8 | data_org[3];
    AcZ = data_org[4] << 8 | data_org[5];
    Tmp = data_org[6] << 8 | data_org[7];
    GyX = data_org[8] << 8 | data_org[9];
    GyY = data_org[10] << 8 | data_org[11];
    GyZ = data_org[12] << 8 | data_org[13];
}

float MPU6050_Lib::getTemperature() {
    return (float)Tmp / 340.0 + 36.53;
}

void MPU6050_Lib::updateQuaternions() {
    axg = (float)(AcX - ax_offset) / ax_gain;
    ayg = (float)(AcY - ay_offset) / ay_gain;
    azg = (float)(AcZ - az_offset) / az_gain;
    
    gxrs = (float)(GyX - gx_offset) / gx_gain * 0.01745329; // a rad/s
    gyrs = (float)(GyY - gy_offset) / gy_gain * 0.01745329;
    gzrs = (float)(GyZ - gz_offset) / gz_gain * 0.01745329;
}

void MPU6050_Lib::MahonyAHRSupdateIMU(float gx, float gy, float gz, float ax, float ay, float az) {
    uint32_t Now = micros();
    
    // Calcular frecuencia de muestreo automáticamente
    if (lastUpdate != 0) {
        sampleFreq = 1000000.0f / (Now - lastUpdate);
    }
    lastUpdate = Now;

    float norm;
    float halfvx, halfvy, halfvz;
    float halfex, halfey, halfez;
    float qa, qb, qc;

    if(!((ax == 0.0f) && (ay == 0.0f) && (az == 0.0f))) {
        norm = sqrt(ax * ax + ay * ay + az * az);
        ax /= norm;
        ay /= norm;
        az /= norm;

        halfvx = q1 * q3 - q0 * q2;
        halfvy = q0 * q1 + q2 * q3;
        halfvz = q0 * q0 - 0.5f + q3 * q3;
    
        halfex = (ay * halfvz - az * halfvy);
        halfey = (az * halfvx - ax * halfvz);
        halfez = (ax * halfvy - ay * halfvx);

        if(twoKi > 0.0f) {
            integralFBx += twoKi * halfex * (1.0f / sampleFreq);
            integralFBy += twoKi * halfey * (1.0f / sampleFreq);
            integralFBz += twoKi * halfez * (1.0f / sampleFreq);
            gx += integralFBx;
            gy += integralFBy;
            gz += integralFBz;
        } else {
            integralFBx = 0.0f;
            integralFBy = 0.0f;
            integralFBz = 0.0f;
        }

        gx += twoKp * halfex;
        gy += twoKp * halfey;
        gz += twoKp * halfez;
    }
    
    gx *= (0.5f * (1.0f / sampleFreq));
    gy *= (0.5f * (1.0f / sampleFreq));
    gz *= (0.5f * (1.0f / sampleFreq));
    
    qa = q0;
    qb = q1;
    qc = q2;
    
    q0 += (-qb * gx - qc * gy - q3 * gz);
    q1 += (qa * gx + qc * gz - q3 * gy);
    q2 += (qa * gy - qb * gz + q3 * gx);
    q3 += (qa * gz + qb * gy - qc * gx);
    
    norm = sqrt(q0 * q0 + q1 * q1 + q2 * q2 + q3 * q3);
    q0 /= norm;
    q1 /= norm;
    q2 /= norm;
    q3 /= norm;
}
void MPU6050_Lib::getRollPitchYaw(float &roll, float &pitch, float &yaw) {
    yaw   = -atan2(2.0f * (q1 * q2 + q0 * q3), q0 * q0 + q1 * q1 - q2 * q2 - q3 * q3) * 57.29577951;
    pitch = asin(2.0f * (q1 * q3 - q0 * q2)) * 57.29577951;
    roll  = atan2(2.0f * (q0 * q1 + q2 * q3), q0 * q0 - q1 * q1 - q2 * q2 + q3 * q3) * 57.29577951;
}

void MPU6050_Lib::getQuaternions(float &q0_out, float &q1_out, float &q2_out, float &q3_out) {
    q0_out = q0;
    q1_out = q1;
    q2_out = q2;
    q3_out = q3;
}

void MPU6050_Lib::setSampleFrequency(float freq) {
    sampleFreq = freq;
}

void MPU6050_Lib::setMahonyGains(float kp, float ki) {
    twoKp = 2.0f * kp;
    twoKi = 2.0f * ki;
}

void MPU6050_Lib::resetFIFO() {
    uint8_t userCtrl = readByte(MPU6050_RA_USER_CTRL);
    userCtrl |= 0x04; // Set FIFO_RST bit
    writeByte(MPU6050_RA_USER_CTRL, userCtrl);
}

void MPU6050_Lib::enableFIFO(bool enable) {
    if (enable) {
        writeByte(MPU6050_RA_FIFO_EN, 0x78); // Enable accel and gyro FIFO
        uint8_t userCtrl = readByte(MPU6050_RA_USER_CTRL);
        userCtrl |= 0x40; // Enable FIFO
        writeByte(MPU6050_RA_USER_CTRL, userCtrl);
    } else {
        writeByte(MPU6050_RA_FIFO_EN, 0x00); // Disable FIFO
        uint8_t userCtrl = readByte(MPU6050_RA_USER_CTRL);
        userCtrl &= ~0x40; // Disable FIFO
        writeByte(MPU6050_RA_USER_CTRL, userCtrl);
    }
}

// ==================== MÉTODOS DE CALIBRACIÓN COMPLETOS ====================

void MPU6050_Lib::runSelfTest(float *destination) {
    uint8_t rawData[4];
    uint8_t selfTest[6];
    float factoryTrim[6];
    
    // Configurar self-test
    writeByte(MPU6050_RA_ACCEL_CONFIG, 0xF0);
    writeByte(MPU6050_RA_GYRO_CONFIG, 0xE0);
    delay(250);
    
    // Leer datos de self-test
    rawData[0] = readByte(MPU6050_RA_SELF_TEST_X);
    rawData[1] = readByte(MPU6050_RA_SELF_TEST_Y);
    rawData[2] = readByte(MPU6050_RA_SELF_TEST_Z);
    rawData[3] = readByte(MPU6050_RA_SELF_TEST_A);
    
    // Extraer valores de self-test
    selfTest[0] = (rawData[0] >> 3) | (rawData[3] & 0x30) >> 4;
    selfTest[1] = (rawData[1] >> 3) | (rawData[3] & 0x0C) >> 2;
    selfTest[2] = (rawData[2] >> 3) | (rawData[3] & 0x03);
    selfTest[3] = rawData[0] & 0x1F;
    selfTest[4] = rawData[1] & 0x1F;
    selfTest[5] = rawData[2] & 0x1F;

    // Calcular factory trim
    factoryTrim[0] = (4096.0 * 0.34) * (pow((0.92 / 0.34), (((float)selfTest[0] - 1.0) / 30.0)));
    factoryTrim[1] = (4096.0 * 0.34) * (pow((0.92 / 0.34), (((float)selfTest[1] - 1.0) / 30.0)));
    factoryTrim[2] = (4096.0 * 0.34) * (pow((0.92 / 0.34), (((float)selfTest[2] - 1.0) / 30.0)));
    factoryTrim[3] = (25.0 * 131.0) * (pow(1.046, ((float)selfTest[3] - 1.0)));
    factoryTrim[4] = (-25.0 * 131.0) * (pow(1.046, ((float)selfTest[4] - 1.0)));
    factoryTrim[5] = (25.0 * 131.0) * (pow(1.046, ((float)selfTest[5] - 1.0)));

    // Calcular resultado como porcentaje
    for (int i = 0; i < 6; i++) {
        destination[i] = 100.0 + 100.0 * ((float)selfTest[i] - factoryTrim[i]) / factoryTrim[i];
    }
    
    // Restaurar configuración normal
    writeByte(MPU6050_RA_ACCEL_CONFIG, 0x10);
    writeByte(MPU6050_RA_GYRO_CONFIG, 0x18);
}

void MPU6050_Lib::calibrate(float *gyroBias, float *accelBias) {
    uint8_t data[12];
    uint16_t ii, packet_count, fifo_count;
    int32_t gyro_bias[3] = {0, 0, 0}, accel_bias[3] = {0, 0, 0};

    // Reset device
    writeByte(MPU6050_RA_PWR_MGMT_1, 0x80);
    delay(100);
    
    // Wake up device and select clock source
    writeByte(MPU6050_RA_PWR_MGMT_1, 0x01);
    writeByte(MPU6050_RA_PWR_MGMT_2, 0x00);
    delay(200);

    // Deshabilitar interrupciones y FIFO
    writeByte(MPU6050_RA_INT_ENABLE, 0x00);
    writeByte(MPU6050_RA_FIFO_EN, 0x00);
    writeByte(MPU6050_RA_PWR_MGMT_1, 0x00);
    writeByte(MPU6050_RA_I2C_MST_CTRL, 0x00);
    writeByte(MPU6050_RA_USER_CTRL, 0x00);
    writeByte(MPU6050_RA_USER_CTRL, 0x0C); // Reset FIFO and I2C
    delay(15);

    // Configurar sensor
    writeByte(MPU6050_RA_CONFIG, 0x01); // 184 Hz, 2ms delay
    writeByte(MPU6050_RA_SMPLRT_DIV, 0x00); // 1kHz sample rate
    writeByte(MPU6050_RA_GYRO_CONFIG, 0x00); // ±250°/s
    writeByte(MPU6050_RA_ACCEL_CONFIG, 0x00); // ±2g

    uint16_t gyrosensitivity = 131;   // = 131 LSB/degrees/sec
    uint16_t accelsensitivity = 16384; // = 16384 LSB/g

    // Configurar FIFO
    writeByte(MPU6050_RA_USER_CTRL, 0x40); // Enable FIFO
    writeByte(MPU6050_RA_FIFO_EN, 0x78); // Enable accel and gyro FIFO
    delay(80); // Wait 80ms for data collection

    // Leer datos del FIFO
    writeByte(MPU6050_RA_FIFO_EN, 0x00); // Disable FIFO
    readBytes(MPU6050_RA_FIFO_COUNTH, 2, &data[0]);
    fifo_count = ((uint16_t)data[0] << 8) | data[1];
    packet_count = fifo_count / 12; // Each packet has 12 bytes

    // Procesar paquetes del FIFO
    for (ii = 0; ii < packet_count; ii++) {
        int16_t accel_temp[3] = {0, 0, 0}, gyro_temp[3] = {0, 0, 0};
        readBytes(MPU6050_RA_FIFO_R_W, 12, &data[0]);
        
        accel_temp[0] = (int16_t)(((int16_t)data[0] << 8) | data[1]);
        accel_temp[1] = (int16_t)(((int16_t)data[2] << 8) | data[3]);
        accel_temp[2] = (int16_t)(((int16_t)data[4] << 8) | data[5]);
        gyro_temp[0] = (int16_t)(((int16_t)data[6] << 8) | data[7]);
        gyro_temp[1] = (int16_t)(((int16_t)data[8] << 8) | data[9]);
        gyro_temp[2] = (int16_t)(((int16_t)data[10] << 8) | data[11]);
        
        accel_bias[0] += (int32_t)accel_temp[0];
        accel_bias[1] += (int32_t)accel_temp[1];
        accel_bias[2] += (int32_t)accel_temp[2];
        gyro_bias[0] += (int32_t)gyro_temp[0];
        gyro_bias[1] += (int32_t)gyro_temp[1];
        gyro_bias[2] += (int32_t)gyro_temp[2];
    }

    // Calcular promedios
    accel_bias[0] /= (int32_t)packet_count;
    accel_bias[1] /= (int32_t)packet_count;
    accel_bias[2] /= (int32_t)packet_count;
    gyro_bias[0] /= (int32_t)packet_count;
    gyro_bias[1] /= (int32_t)packet_count;
    gyro_bias[2] /= (int32_t)packet_count;

    // Ajustar bias del acelerómetro para gravedad (asumiendo que Z apunta hacia arriba)
    if (accel_bias[2] > 0L) {
        accel_bias[2] -= (int32_t)accelsensitivity;
    } else {
        accel_bias[2] += (int32_t)accelsensitivity;
    }

    // Configurar offsets del giroscopio
    data[0] = (-gyro_bias[0] / 4 >> 8) & 0xFF;
    data[1] = (-gyro_bias[0] / 4) & 0xFF;
    data[2] = (-gyro_bias[1] / 4 >> 8) & 0xFF;
    data[3] = (-gyro_bias[1] / 4) & 0xFF;
    data[4] = (-gyro_bias[2] / 4 >> 8) & 0xFF;
    data[5] = (-gyro_bias[2] / 4) & 0xFF;

    writeByte(MPU6050_RA_XG_OFFS_USRH, data[0]);
    writeByte(MPU6050_RA_XG_OFFS_USRL, data[1]);
    writeByte(MPU6050_RA_YG_OFFS_USRH, data[2]);
    writeByte(MPU6050_RA_YG_OFFS_USRL, data[3]);
    writeByte(MPU6050_RA_ZG_OFFS_USRH, data[4]);
    writeByte(MPU6050_RA_ZG_OFFS_USRL, data[5]);

    // Configurar offsets del acelerómetro
    int32_t accel_bias_reg[3] = {0, 0, 0};
    readBytes(MPU6050_RA_XA_OFFS_H, 2, &data[0]);
    accel_bias_reg[0] = (int16_t)((int16_t)data[0] << 8) | data[1];
    readBytes(MPU6050_RA_YA_OFFS_H, 2, &data[0]);
    accel_bias_reg[1] = (int16_t)((int16_t)data[0] << 8) | data[1];
    readBytes(MPU6050_RA_ZA_OFFS_H, 2, &data[0]);
    accel_bias_reg[2] = (int16_t)((int16_t)data[0] << 8) | data[1];

    uint32_t mask = 1uL;
    uint8_t mask_bit[3] = {0, 0, 0};
    
    for(ii = 0; ii < 3; ii++) {
        if(accel_bias_reg[ii] & mask) mask_bit[ii] = 0x01;
    }

    // Construir los registros de bias
    accel_bias_reg[0] -= (accel_bias[0] / 8);
    accel_bias_reg[1] -= (accel_bias[1] / 8);
    accel_bias_reg[2] -= (accel_bias[2] / 8);

    data[0] = (accel_bias_reg[0] >> 8) & 0xFF;
    data[1] = (accel_bias_reg[0]) & 0xFF;
    data[1] = data[1] | mask_bit[0];
    data[2] = (accel_bias_reg[1] >> 8) & 0xFF;
    data[3] = (accel_bias_reg[1]) & 0xFF;
    data[3] = data[3] | mask_bit[1];
    data[4] = (accel_bias_reg[2] >> 8) & 0xFF;
    data[5] = (accel_bias_reg[2]) & 0xFF;
    data[5] = data[5] | mask_bit[2];

    writeByte(MPU6050_RA_XA_OFFS_H, data[0]);
    writeByte(MPU6050_RA_XA_OFFS_L_TC, data[1]);
    writeByte(MPU6050_RA_YA_OFFS_H, data[2]);
    writeByte(MPU6050_RA_YA_OFFS_L_TC, data[3]);
    writeByte(MPU6050_RA_ZA_OFFS_H, data[4]);
    writeByte(MPU6050_RA_ZA_OFFS_L_TC, data[5]);

    // Convertir a valores flotantes para retorno
    gyroBias[0] = (float)gyro_bias[0] / (float)gyrosensitivity;
    gyroBias[1] = (float)gyro_bias[1] / (float)gyrosensitivity;
    gyroBias[2] = (float)gyro_bias[2] / (float)gyrosensitivity;

    accelBias[0] = (float)accel_bias[0] / (float)accelsensitivity;
    accelBias[1] = (float)accel_bias[1] / (float)accelsensitivity;
    accelBias[2] = (float)accel_bias[2] / (float)accelsensitivity;
}

// ==================== MÉTODOS DE COMUNICACIÓN I2C ====================

void MPU6050_Lib::writeByte(uint8_t subAddress, uint8_t data) {
    Wire.beginTransmission(deviceAddress);
    Wire.write(subAddress);
    Wire.write(data);
    Wire.endTransmission();
}

uint8_t MPU6050_Lib::readByte(uint8_t subAddress) {
    uint8_t data;
    Wire.beginTransmission(deviceAddress);
    Wire.write(subAddress);
    Wire.endTransmission(false);
    Wire.requestFrom(deviceAddress, (uint8_t)1);
    data = Wire.read();
    return data;
}

void MPU6050_Lib::readBytes(uint8_t subAddress, uint8_t count, uint8_t *dest) {
    Wire.beginTransmission(deviceAddress);
    Wire.write(subAddress);
    Wire.endTransmission(false);
    uint8_t i = 0;
    Wire.requestFrom(deviceAddress, count);
    while (Wire.available() && i < count) {
        dest[i++] = Wire.read();
    }
}