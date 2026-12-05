package dart_objects;

import java.util.Objects;

public class DartString extends DartObject {

    private String value;

    public DartString(String value) {
        this.value = value;
    }

    public String getValue() {
        return value;
    }

    public void set(DartString value) {
        this.value = value.value;
    }

    public void set(String value) {
        this.value = value;
    }


    // геттеры
    public DartBool isEmpty() {
        return new DartBool(value.isEmpty());
    }

    public DartBool isNotEmpty() {
        return new DartBool(!value.isEmpty());
    }

    public DartInt length() {
        return new DartInt(value.length());
    }




    public DartInt indexOf(DartString pattern) {
        return new DartInt(value.indexOf(pattern.value));
    }

    public DartInt indexOf(DartString pattern, DartInt start) {
        return new DartInt(value.indexOf(pattern.value, (int) start.longValue()));
    }

    public DartInt lastIndexOf(DartString pattern) {
        return new DartInt(value.lastIndexOf(pattern.value));
    }

    public DartInt lastIndexOf(DartString pattern, DartInt start) {
        return new DartInt(value.lastIndexOf(pattern.value, (int) start.longValue()));
    }

    public DartString replaceAll(DartString from, DartString replace) {
        return new DartString(value.replace(from.value, replace.value));
    }

    public DartString toLowerCase() {
        return new DartString(value.toLowerCase());
    }

    public DartString toUpperCase() {
        return new DartString(value.toUpperCase());
    }

    public DartString trim() {
        return new DartString(value.trim());
    }


    // операторы
    // *
    public DartString mulNewString(DartInt times) {

        return new DartString(value.repeat((int) times.longValue()));
    }

    // *=
    public void mulString(DartInt times) {
        value = value.repeat((int) times.longValue());
    }

    // +
    public DartString addNewString(DartString other) {
        return new DartString(value + other.value);
    }

    // +=
    public void addString(DartString other) {
        value += other.value;
    }

    @Override
    public DartBool equal(DartObject other) {
        if (!(other instanceof DartString))
            return new DartBool(false);

        char[] str1 = value.toCharArray();
        char[] str2 = ((DartString) other).value.toCharArray();

        if (str1.length != str2.length)
            return new DartBool(false);

        for (int i = 0; i < str1.length; i++) {
            if (str1[i] != str2[i])
                return new DartBool(false);
        }

        return new DartBool(true);
    }


    public DartString get(DartInt index) {
        int i = checkIndex(index);
        String str = String.valueOf(value.toCharArray()[i]);

        return new DartString(str);
    }



    @Override
    public DartString dartToString() {
        return this;
    }

    @Override
    public DartInt dartHashCode() {
        return new DartInt(Objects.hash(value));
    }


    // вспомогательные методы
    private int checkIndex(DartInt index) {
        long value = index.longValue();

        if (value < 0 || value >= this.value.length()) {
            if (this.value.length() == 0)
                throw new IllegalArgumentException("RangeError (index): Invalid value: Valid value range is empty: " + value);
            if (this.value.length() == 1)
                throw new IllegalArgumentException("RangeError (index): Invalid value: Only valid value is 0: " + value);

            throw new IllegalArgumentException("RangeError (index): Invalid value: Not in inclusive range 0.." + (this.value.length() - 1) + ": " + value);
        }

        return (int) value;
    }
}
