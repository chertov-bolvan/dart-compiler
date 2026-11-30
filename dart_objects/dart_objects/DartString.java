package dart_objects;

import java.util.Objects;

public class DartString extends DartObject {

    private final String value;

    public DartString(String value) {
        this.value = value;
    }

    public String getValue() {
        return value;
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
        return new DartString(value.replaceAll(from.value, replace.value));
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





    @Override
    public DartString dartToString() {
        return this;
    }

    @Override
    public DartInt dartHashCode() {
        return new DartInt(Objects.hash(value));
    }
}
