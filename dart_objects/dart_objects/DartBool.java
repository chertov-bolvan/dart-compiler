package dart_objects;

import java.util.Objects;

public class DartBool extends DartObject{

    private final boolean value;

    public DartBool(boolean value) {
        this.value = value;
    }

    public boolean getValue() {
        return value;
    }


    //операторы
    public DartBool and(DartBool other) {
        return new DartBool(this.value && other.value);
    }

    public DartBool or(DartBool other) {
        return new DartBool(this.value || other.value);
    }

    public DartBool not() {
        return new DartBool(!value);
    }

    @Override
    public DartBool equal(DartObject other) {
        return new DartBool(other instanceof DartBool && value == ((DartBool) other).value);
    }


    @Override
    public DartInt dartHashCode() {
        return new DartInt(Objects.hash(value));
    }

    @Override
    public DartString dartToString() {
        return new DartString(Boolean.toString(value));
    }
}
