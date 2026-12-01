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

    @Override
    public DartInt dartHashCode() {
        return new DartInt(Objects.hash(value));
    }

    @Override
    public DartString dartToString() {
        return new DartString(Boolean.toString(value));
    }
}
